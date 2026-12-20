/* MedMate Smart Medicine Scanner — Browser-based OCR integration */

(function (global) {
  "use strict";

  const TESSERACT_CDN_URL =
    "https://cdn.jsdelivr.net/npm/tesseract.js@5/dist/tesseract.min.js";
  const ALLOWED_EXTENSIONS = /\.(jpe?g|png)$/i;
  const ALLOWED_MIME_TYPES = ["image/jpeg", "image/jpg", "image/png"];
  const MAX_FILE_BYTES = 15 * 1024 * 1024; /* 15 MB */

  const MONTH_NAMES = {
    jan: 1, january: 1,
    feb: 2, february: 2,
    mar: 3, march: 3,
    apr: 4, april: 4,
    may: 5,
    jun: 6, june: 6,
    jul: 7, july: 7,
    aug: 8, august: 8,
    sep: 9, sept: 9, september: 9,
    oct: 10, october: 10,
    nov: 11, november: 11,
    dec: 12, december: 12,
  };

  /* Packaging noise lines that should not be picked as a medicine name. */
  const NOISE_LINE_RE =
    /\b(mfg|mfd|exp|expiry|expires|use\s*by|use\s*before|best\s*before|batch|b\.?\s*no|lot|mrp|rs\.?|inr|price|incl\.?|taxes|store\s+in|keep\s+out|children|cool|dry|place|temperature|protect\s+from|moisture|light|rx|schedule\s+[a-z0-9]+|warning|caution|dosage|directions|manufactured\s+by|marketed\s+by|distributed\s+by|lic\.?\s*no|regd\.?|pvt\.?\s*ltd|ltd\.?|inc\.?|pharma(?:ceuticals)?|laboratories|labs|india|road|street|plot|sector|pin\s*code|www\.|http|email|tel|fax|barcode|ndc|gtin|strips?|blister|net\s*qty|contents|composition|each\s+(?:film|uncoated|tablet|capsule|ml)|excipients|colours?|colors?|approved|usp|ip|bp)\b/i;

  const EXPIRY_LABEL_RE =
    /\b(?:exp(?:iry|ires|\.?)(?:\s*(?:date|dt\.?))?|use\s*(?:before|by)|best\s*before|bb)\b\s*[:.\-#]?\s*/i;

  const MFG_LABEL_RE =
    /\b(?:mfg|mfd|manuf(?:actured)?|dom|pkd|packed|date\s+of\s+mfg|mfg\.?\s*date|mfd\.?\s*date)\b\s*[:.\-#]?\s*/i;

  const STRENGTH_RE =
    /\b\d+(?:\.\d+)?\s*(?:mg|mcg|ug|g|gm|ml|iu|%)\b/i;

  /* ---------------- Pure Calendar & Validation Helpers ---------------- */

  function isLeapYear(year) {
    return (year % 4 === 0 && year % 100 !== 0) || year % 400 === 0;
  }

  function daysInMonth(year, month) {
    const table = [31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31];
    if (month < 1 || month > 12) return 0;
    if (month === 2 && isLeapYear(year)) return 29;
    return table[month - 1];
  }

  function pad2(num) {
    return String(num).padStart(2, "0");
  }

  function normalizeYear(rawYear) {
    const n = Number(rawYear);
    if (!Number.isInteger(n)) return null;
    if (String(rawYear).length === 2) {
      return n >= 70 ? 1900 + n : 2000 + n;
    }
    if (n >= 1900 && n <= 2199) return n;
    return null;
  }

  function formatIsoDate(year, month, day) {
    if (!Number.isInteger(year) || !Number.isInteger(month) || !Number.isInteger(day)) {
      return null;
    }
    if (year < 1900 || year > 9999) return null;
    const maxDay = daysInMonth(year, month);
    if (maxDay === 0 || day < 1 || day > maxDay) return null;
    return `${year}-${pad2(month)}-${pad2(day)}`;
  }

  function formatMonthYear(year, month) {
    if (!Number.isInteger(year) || !Number.isInteger(month) || month < 1 || month > 12) {
      return null;
    }
    if (year < 1900 || year > 9999) return null;
    return `${pad2(month)}/${year}`;
  }

  function normalizeOcrDigits(segment) {
    return String(segment || "")
      .replace(/[OoQq]/g, "0")
      .replace(/[Il|]/g, "1")
      .replace(/[–—]/g, "-")
      .replace(/\s*([/\-.])\s*/g, "$1");
  }

  /* ---------------- Date Pattern Parsing ---------------- */

  function parseDateCandidatesFromSegment(segment) {
    const cleaned = normalizeOcrDigits(segment);
    const results = [];
    const seen = new Set();

    function pushResult(entry) {
      const key = `${entry.kind}:${entry.isoDate || entry.monthYear}:${entry.raw}`;
      if (seen.has(key)) return;
      seen.add(key);
      results.push(entry);
    }

    /* 1. YYYY-MM-DD or YYYY/MM/DD or YYYY.MM.DD */
    const ymdRe = /\b(\d{4})[/\-.](\d{1,2})[/\-.](\d{1,2})\b/g;
    let m;
    while ((m = ymdRe.exec(cleaned)) !== null) {
      const year = normalizeYear(m[1]);
      const month = Number(m[2]);
      const day = Number(m[3]);
      const iso = year ? formatIsoDate(year, month, day) : null;
      if (iso) {
        pushResult({ kind: "full", isoDate: iso, monthYear: null, raw: m[0] });
      }
    }

    /* 2. DD/MM/YYYY or DD-MM-YYYY or DD.MM.YYYY (ignore if already matched as part of YYYY-MM-DD) */
    const dmyRe = /\b(\d{1,2})[/\-.](\d{1,2})[/\-.](\d{4})\b/g;
    while ((m = dmyRe.exec(cleaned)) !== null) {
      const p1 = Number(m[1]);
      const p2 = Number(m[2]);
      const year = normalizeYear(m[3]);
      if (!year) continue;

      if (p1 > 12 && p2 >= 1 && p2 <= 12) {
        const iso = formatIsoDate(year, p2, p1);
        if (iso) pushResult({ kind: "full", isoDate: iso, monthYear: null, raw: m[0] });
      } else if (p2 > 12 && p1 >= 1 && p1 <= 12) {
        /* Unmistakably MM/DD/YYYY */
        const iso = formatIsoDate(year, p1, p2);
        if (iso) pushResult({ kind: "full", isoDate: iso, monthYear: null, raw: m[0] });
      } else if (p1 >= 1 && p1 <= 12 && p2 >= 1 && p2 <= 12) {
        /* Both valid as DD/MM/YYYY (standard medicine packaging format) and MM/DD/YYYY */
        const isoDmy = formatIsoDate(year, p2, p1);
        if (p1 === p2 && isoDmy) {
          pushResult({ kind: "full", isoDate: isoDmy, monthYear: null, raw: m[0] });
        } else if (isoDmy) {
          pushResult({
            kind: "ambiguous_full",
            isoDate: isoDmy,
            monthYear: null,
            raw: m[0],
          });
        }
      }
    }

    /* 3. DD MMM YYYY or DD MMM YY (e.g., 15 AUG 2027) */
    const dMonYRe =
      /\b(\d{1,2})[\s/\-.]+(jan(?:uary)?|feb(?:ruary)?|mar(?:ch)?|apr(?:il)?|may|jun(?:e)?|jul(?:y)?|aug(?:ust)?|sept?(?:ember)?|oct(?:ober)?|nov(?:ember)?|dec(?:ember)?)[\s/\-.]+(\d{2}|\d{4})\b/gi;
    while ((m = dMonYRe.exec(segment)) !== null) {
      const day = Number(m[1]);
      const month = MONTH_NAMES[m[2].toLowerCase()];
      const year = normalizeYear(m[3]);
      const iso = year && month ? formatIsoDate(year, month, day) : null;
      if (iso) {
        pushResult({ kind: "full", isoDate: iso, monthYear: null, raw: m[0].trim() });
      }
    }

    /* 4. MMM YYYY or MMM YY (e.g., DEC 2027, AUG-27) — month/year only */
    const monYRe =
      /\b(jan(?:uary)?|feb(?:ruary)?|mar(?:ch)?|apr(?:il)?|may|jun(?:e)?|jul(?:y)?|aug(?:ust)?|sept?(?:ember)?|oct(?:ober)?|nov(?:ember)?|dec(?:ember)?)[\s/\-.]+(\d{2}|\d{4})\b/gi;
    while ((m = monYRe.exec(segment)) !== null) {
      /* Skip if part of a full DD MMM YYYY already matched */
      if (results.some((r) => r.kind === "full" && r.raw.toLowerCase().includes(m[0].trim().toLowerCase()))) {
        continue;
      }
      const month = MONTH_NAMES[m[1].toLowerCase()];
      const year = normalizeYear(m[2]);
      const my = year && month ? formatMonthYear(year, month) : null;
      if (my) {
        pushResult({ kind: "month_year", isoDate: null, monthYear: my, raw: m[0].trim() });
      }
    }

    /* 5. MM/YYYY, MM-YYYY, MM/YY, MM-YY (skip tokens that belong to a full 3-part date) */
    const myRe = /\b(\d{1,2})[/\-.](\d{2}|\d{4})\b/g;
    while ((m = myRe.exec(cleaned)) !== null) {
      const start = m.index;
      const end = start + m[0].length;
      const prevChar = start > 0 ? cleaned[start - 1] : "";
      const nextChar = end < cleaned.length ? cleaned[end] : "";
      if (prevChar === "/" || prevChar === "-" || prevChar === "." ||
          nextChar === "/" || nextChar === "-" || nextChar === ".") {
        continue;
      }
      const month = Number(m[1]);
      const year = normalizeYear(m[2]);
      const my = year && month >= 1 && month <= 12 ? formatMonthYear(year, month) : null;
      if (my) {
        pushResult({ kind: "month_year", isoDate: null, monthYear: my, raw: m[0] });
      }
    }

    return results;
  }

  /* ---------------- Genuine Expiry Date Extractor ---------------- */

  function extractExpiryDate(rawText) {
    const text = String(rawText || "").trim();
    if (!text) {
      return {
        status: "not_found",
        isoDate: "",
        monthYear: "",
        rawMatch: "",
        candidates: [],
        message: "No readable text detected in the expiry photo. Please enter the expiry date manually.",
      };
    }

    const lines = text
      .split(/\r?\n/)
      .map((line) => line.replace(/\s+/g, " ").trim())
      .filter(Boolean);

    const expiryMatches = [];
    const mfgMatches = [];
    const unlabeledMatches = [];

    for (let i = 0; i < lines.length; i++) {
      const line = lines[i];
      const expMatch = EXPIRY_LABEL_RE.exec(line);
      const mfgMatch = MFG_LABEL_RE.exec(line);

      if (expMatch && mfgMatch) {
        /* Both labels appear on the same line: isolate only the segment belonging to EXP. */
        let expSegment = "";
        if (expMatch.index > mfgMatch.index) {
          expSegment = line.slice(expMatch.index);
        } else {
          expSegment = line.slice(expMatch.index, mfgMatch.index);
        }
        const mfgSegment =
          mfgMatch.index > expMatch.index
            ? line.slice(mfgMatch.index)
            : line.slice(mfgMatch.index, expMatch.index);

        parseDateCandidatesFromSegment(expSegment).forEach((d) =>
          expiryMatches.push({ ...d, context: expSegment.trim() })
        );
        parseDateCandidatesFromSegment(mfgSegment).forEach((d) =>
          mfgMatches.push({ ...d, context: mfgSegment.trim() })
        );
      } else if (expMatch) {
        const afterExp = line.slice(expMatch.index + expMatch[0].length);
        let found = parseDateCandidatesFromSegment(afterExp);
        let context = line;
        /* Handle label on one line and date on the very next line (unless next line is MFG). */
        if (found.length === 0 && i + 1 < lines.length && !MFG_LABEL_RE.test(lines[i + 1])) {
          found = parseDateCandidatesFromSegment(lines[i + 1]);
          context = `${line} ${lines[i + 1]}`;
        }
        found.forEach((d) => expiryMatches.push({ ...d, context }));
      } else if (mfgMatch) {
        const afterMfg = line.slice(mfgMatch.index + mfgMatch[0].length);
        let found = parseDateCandidatesFromSegment(afterMfg);
        if (found.length === 0 && i + 1 < lines.length && !EXPIRY_LABEL_RE.test(lines[i + 1])) {
          found = parseDateCandidatesFromSegment(lines[i + 1]);
        }
        found.forEach((d) => mfgMatches.push({ ...d, context: line }));
      } else {
        parseDateCandidatesFromSegment(line).forEach((d) =>
          unlabeledMatches.push({ ...d, context: line })
        );
      }
    }

    /* Case 1: Clear expiry-labeled date(s) detected (MFG/MFD ignored). */
    if (expiryMatches.length > 0) {
      const uniqueTargets = new Set(
        expiryMatches.map((d) => d.isoDate || d.monthYear)
      );

      if (uniqueTargets.size > 1) {
        return {
          status: "ambiguous",
          isoDate: "",
          monthYear: "",
          rawMatch: expiryMatches.map((d) => d.raw).join(", "),
          candidates: expiryMatches,
          message:
            "Multiple different expiry dates were detected. Please review and enter the correct expiry date manually.",
        };
      }

      const best = expiryMatches[0];
      if (best.kind === "full") {
        return {
          status: "matched",
          isoDate: best.isoDate,
          monthYear: "",
          rawMatch: best.context,
          candidates: expiryMatches,
          message: "Expiry date detected. Please verify it matches the package before saving.",
        };
      }

      if (best.kind === "ambiguous_full") {
        return {
          status: "ambiguous",
          isoDate: best.isoDate,
          monthYear: "",
          rawMatch: best.context,
          candidates: expiryMatches,
          message:
            `Detected date "${best.raw}" could be day/month or month/day. Please verify and confirm the full date (YYYY-MM-DD).`,
        };
      }

      /* Month & Year only — DO NOT silently invent a day! */
      return {
        status: "needs_day",
        isoDate: "",
        monthYear: best.monthYear,
        rawMatch: best.context,
        candidates: expiryMatches,
        message:
          `Packaging shows only month and year (${best.monthYear}). MedMate requires a full date (YYYY-MM-DD) — please select or confirm the exact day.`,
      };
    }

    /* Case 2: Only manufacturing date (MFG/MFD) found — never treat as expiry! */
    if (mfgMatches.length > 0) {
      return {
        status: "not_found",
        isoDate: "",
        monthYear: "",
        rawMatch: mfgMatches[0].context,
        candidates: [],
        message:
          "Only a manufacturing date (MFG/MFD) was detected. No expiry date was assumed — please enter the expiry date manually or rescan the expiry label.",
      };
    }

    /* Case 3: Bare unlabeled date(s) — never silently assume the first date is expiry! */
    if (unlabeledMatches.length > 0) {
      return {
        status: "ambiguous",
        isoDate: "",
        monthYear: "",
        rawMatch: unlabeledMatches.map((d) => d.raw).join(", "),
        candidates: unlabeledMatches,
        message:
          `Date text found (${unlabeledMatches.map((d) => d.raw).join(", ")}), but no expiry label (EXP / Expiry / Use Before) was detected. Please enter or confirm the expiry date manually.`,
      };
    }

    return {
      status: "not_found",
      isoDate: "",
      monthYear: "",
      rawMatch: "",
      candidates: [],
      message:
        "No valid expiry date could be recognized. Please enter the expiry date manually or try a clearer, well-lit photo.",
    };
  }

  /* ---------------- Genuine Medicine Name Extractor ---------------- */

  function extractMedicineNameCandidates(rawText) {
    const text = String(rawText || "").trim();
    if (!text) return [];

    const rawLines = text
      .split(/\r?\n/)
      .map((l) => l.replace(/[^A-Za-z0-9%+\-./() ]+/g, " ").replace(/\s+/g, " ").trim())
      .filter((l) => l.length >= 3);

    const scored = [];
    const seen = new Set();

    for (let i = 0; i < rawLines.length; i++) {
      const line = rawLines[i];
      if (NOISE_LINE_RE.test(line)) continue;
      if (!/[A-Za-z]{3,}/.test(line)) continue;
      /* Skip lines that are mostly digits/dates */
      const alphaCount = (line.match(/[A-Za-z]/g) || []).length;
      if (alphaCount < 3 || alphaCount / line.length < 0.4) continue;
      if (line.length > 75) continue;

      let score = 0;
      if (STRENGTH_RE.test(line)) score += 6;
      if (/^[A-Z][A-Za-z0-9+\- ]{2,}$/.test(line)) score += 3;
      if (/^[A-Z]{4,}/.test(line)) score += 2;
      if (i <= 2) score += 2;
      if (/\b(tablet|capsule|syrup|drops|cream|gel|ointment|injection|suspension|solution)\b/i.test(line)) {
        score += 2;
      }

      const words = line.split(" ").filter(Boolean);
      if (words.length >= 1 && words.length <= 5) score += 2;
      if (words.length > 7) score -= 3;

      const normalized = line.replace(/^[\-./() ]+|[\-./() ]+$/g, "").trim();
      const key = normalized.toLowerCase();
      if (!normalized || seen.has(key)) continue;
      seen.add(key);

      scored.push({ name: normalized, score });
    }

    scored.sort((a, b) => b.score - a.score);
    return scored.slice(0, 4).map((item) => item.name);
  }

  /* Export pure parsers for Node.js automated testing. */
  global.MedMateScannerParsers = {
    isLeapYear,
    daysInMonth,
    formatIsoDate,
    parseDateCandidatesFromSegment,
    extractExpiryDate,
    extractMedicineNameCandidates,
  };

  /* Skip DOM wiring when loaded in Node.js for unit tests. */
  if (typeof document === "undefined") {
    return;
  }

  /* ---------------- Browser OCR Integration (Tesseract.js) ---------------- */

  let tesseractLoadPromise = null;
  let state = {
    nameFile: null,
    nameUrl: null,
    expiryFile: null,
    expiryUrl: null,
    lastResult: null,
    bound: false,
  };

  function loadTesseract() {
    if (global.Tesseract && typeof global.Tesseract.recognize === "function") {
      return Promise.resolve(global.Tesseract);
    }
    if (tesseractLoadPromise) {
      return tesseractLoadPromise;
    }

    tesseractLoadPromise = new Promise((resolve, reject) => {
      const script = document.createElement("script");
      script.src = TESSERACT_CDN_URL;
      script.async = true;
      script.onload = () => {
        if (global.Tesseract && typeof global.Tesseract.recognize === "function") {
          resolve(global.Tesseract);
        } else {
          tesseractLoadPromise = null;
          reject(new Error("Text recognition library failed to initialize."));
        }
      };
      script.onerror = () => {
        tesseractLoadPromise = null;
        reject(
          new Error(
            "Unable to load the scanning tool. Check your internet connection or enter details manually."
          )
        );
      };
      document.head.appendChild(script);
    });

    return tesseractLoadPromise;
  }

  function validateImageFile(file) {
    if (!file) return "No file selected.";
    const typeOk = file.type ? ALLOWED_MIME_TYPES.includes(file.type.toLowerCase()) : false;
    const extOk = ALLOWED_EXTENSIONS.test(file.name || "");
    if (!typeOk && !extOk) {
      return "Unsupported file format. Please upload a JPG, JPEG, or PNG photo.";
    }
    if (file.size === 0) {
      return "The selected image file is empty.";
    }
    if (file.size > MAX_FILE_BYTES) {
      return "Image is too large. Please upload a photo smaller than 15 MB.";
    }
    return null;
  }

  /* Gentle canvas preprocessing: upscale tiny crops and increase grayscale contrast. */
  function preprocessImageForOcr(file) {
    return new Promise((resolve) => {
      const url = URL.createObjectURL(file);
      const img = new Image();
      img.onload = () => {
        try {
          const maxDim = 1800;
          const minDim = 900;
          let width = img.naturalWidth || img.width;
          let height = img.naturalHeight || img.height;

          const longest = Math.max(width, height);
          if (longest > maxDim) {
            const scale = maxDim / longest;
            width = Math.round(width * scale);
            height = Math.round(height * scale);
          } else if (longest > 0 && longest < minDim) {
            const scale = Math.min(2, minDim / longest);
            width = Math.round(width * scale);
            height = Math.round(height * scale);
          }

          const canvas = document.createElement("canvas");
          canvas.width = width;
          canvas.height = height;
          const ctx = canvas.getContext("2d");
          ctx.drawImage(img, 0, 0, width, height);

          const imgData = ctx.getImageData(0, 0, width, height);
          const d = imgData.data;
          for (let i = 0; i < d.length; i += 4) {
            const gray = 0.299 * d[i] + 0.587 * d[i + 1] + 0.114 * d[i + 2];
            const contrasted = Math.max(0, Math.min(255, (gray - 128) * 1.35 + 128));
            d[i] = contrasted;
            d[i + 1] = contrasted;
            d[i + 2] = contrasted;
          }
          ctx.putImageData(imgData, 0, 0);

          URL.revokeObjectURL(url);
          resolve(canvas);
        } catch (_err) {
          URL.revokeObjectURL(url);
          resolve(file);
        }
      };
      img.onerror = () => {
        URL.revokeObjectURL(url);
        resolve(file);
      };
      img.src = url;
    });
  }

  function showScannerError(msg) {
    const el = document.getElementById("scanner-error");
    if (!el) return;
    if (msg) {
      el.textContent = msg;
      el.classList.remove("hidden");
    } else {
      el.textContent = "";
      el.classList.add("hidden");
    }
  }

  function setProgress(active, message) {
    const el = document.getElementById("scanner-progress");
    const msgEl = document.getElementById("scanner-progress-text");
    if (el) el.classList.toggle("hidden", !active);
    if (msgEl && message) msgEl.textContent = message;

    const scanBtn = document.getElementById("scanner-run-btn");
    if (scanBtn) {
      scanBtn.disabled = active || (!state.nameFile && !state.expiryFile);
    }
  }

  function updateSlotUi(slot) {
    const isName = slot === "name";
    const file = isName ? state.nameFile : state.expiryFile;
    const url = isName ? state.nameUrl : state.expiryUrl;
    const dropEl = document.getElementById(`scan-${slot}-drop`);
    const previewEl = document.getElementById(`scan-${slot}-preview`);
    const imgEl = document.getElementById(`scan-${slot}-img`);
    const nameEl = document.getElementById(`scan-${slot}-filename`);

    if (!dropEl || !previewEl || !imgEl) return;

    if (file && url) {
      imgEl.src = url;
      if (nameEl) nameEl.textContent = file.name;
      dropEl.classList.add("hidden");
      previewEl.classList.remove("hidden");
    } else {
      imgEl.removeAttribute("src");
      if (nameEl) nameEl.textContent = "";
      previewEl.classList.add("hidden");
      dropEl.classList.remove("hidden");
    }

    const scanBtn = document.getElementById("scanner-run-btn");
    if (scanBtn) {
      scanBtn.disabled = !state.nameFile && !state.expiryFile;
    }
  }

  function clearSlot(slot) {
    const isName = slot === "name";
    if (isName) {
      if (state.nameUrl) URL.revokeObjectURL(state.nameUrl);
      state.nameFile = null;
      state.nameUrl = null;
    } else {
      if (state.expiryUrl) URL.revokeObjectURL(state.expiryUrl);
      state.expiryFile = null;
      state.expiryUrl = null;
    }
    const input = document.getElementById(`scan-${slot}-input`);
    if (input) input.value = "";
    updateSlotUi(slot);
  }

  function handleFileSelected(slot, file) {
    showScannerError("");
    const err = validateImageFile(file);
    if (err) {
      showScannerError(err);
      const input = document.getElementById(`scan-${slot}-input`);
      if (input) input.value = "";
      return;
    }

    clearSlot(slot);
    const url = URL.createObjectURL(file);
    if (slot === "name") {
      state.nameFile = file;
      state.nameUrl = url;
    } else {
      state.expiryFile = file;
      state.expiryUrl = url;
    }
    updateSlotUi(slot);
  }

  function hideReview() {
    const panel = document.getElementById("scanner-review");
    if (panel) panel.classList.add("hidden");
    state.lastResult = null;
  }

  function renderReview(result) {
    state.lastResult = result;
    const panel = document.getElementById("scanner-review");
    if (!panel) return;

    const nameInput = document.getElementById("scan-review-name");
    const expiryInput = document.getElementById("scan-review-expiry");
    const statusBadge = document.getElementById("scan-review-status");
    const candidatesWrap = document.getElementById("scan-name-candidates");
    const expiryNote = document.getElementById("scan-expiry-note");
    const rawExpiryEl = document.getElementById("scan-expiry-raw");
    const rawWrap = document.getElementById("scan-expiry-raw-wrap");

    /* Medicine name field & multiple candidate chips */
    const candidates = result.nameCandidates || [];
    nameInput.value = candidates[0] || "";

    candidatesWrap.innerHTML = "";
    if (candidates.length > 1) {
      const label = document.createElement("span");
      label.className = "scan-hint";
      label.textContent = "Other detected options:";
      candidatesWrap.appendChild(label);

      candidates.forEach((cand) => {
        const chip = document.createElement("button");
        chip.type = "button";
        chip.className = "scan-chip";
        chip.textContent = cand;
        chip.addEventListener("click", () => {
          nameInput.value = cand;
          nameInput.focus();
        });
        candidatesWrap.appendChild(chip);
      });
      candidatesWrap.classList.remove("hidden");
    } else {
      candidatesWrap.classList.add("hidden");
    }

    /* Expiry date field, original raw text, and honest status message */
    const exp = result.expiryInfo;
    if (exp) {
      expiryInput.value = exp.isoDate || "";
      if (exp.rawMatch) {
        rawExpiryEl.textContent = exp.rawMatch;
        rawWrap.classList.remove("hidden");
      } else {
        rawExpiryEl.textContent = "";
        rawWrap.classList.add("hidden");
      }
      expiryNote.textContent = exp.message || "";
      expiryNote.classList.remove("hidden", "note-success", "note-warning");
      expiryNote.classList.add(exp.status === "matched" ? "note-success" : "note-warning");
    } else {
      expiryInput.value = "";
      rawWrap.classList.add("hidden");
      expiryNote.classList.add("hidden");
    }

    /* Overall recognition status badge */
    const conf = result.avgConfidence;
    statusBadge.className = "badge";
    if (conf !== null && conf >= 70 && (candidates.length > 0 || (exp && exp.status === "matched"))) {
      statusBadge.classList.add("badge-valid");
      statusBadge.textContent = `Recognition confidence: ${Math.round(conf)}%`;
    } else if (conf !== null && conf > 0) {
      statusBadge.classList.add("badge-near");
      statusBadge.textContent = `Please verify carefully (${Math.round(conf)}% confidence)`;
    } else {
      statusBadge.classList.add("badge-expired");
      statusBadge.textContent = "Manual verification needed";
    }

    panel.classList.remove("hidden");
  }

  async function runScan() {
    if (!state.nameFile && !state.expiryFile) {
      showScannerError("Upload at least one medicine photo before scanning.");
      return;
    }

    showScannerError("");
    hideReview();
    setProgress(true, "Preparing scanner...");

    try {
      const Tesseract = await loadTesseract();
      const confidences = [];
      let nameCandidates = [];
      let expiryInfo = null;

      if (state.nameFile) {
        setProgress(true, "Reading medicine name photo...");
        const processed = await preprocessImageForOcr(state.nameFile);
        const res = await Tesseract.recognize(processed, "eng");
        const text = res && res.data ? res.data.text || "" : "";
        const conf = res && res.data && typeof res.data.confidence === "number"
          ? res.data.confidence
          : null;
        if (conf !== null) confidences.push(conf);
        nameCandidates = extractMedicineNameCandidates(text);
        if (nameCandidates.length === 0 && !text.trim()) {
          showScannerError(
            "Could not read text from the medicine name photo. Try a clearer, well-lit image or enter the name manually."
          );
        }
      }

      if (state.expiryFile) {
        setProgress(true, "Reading expiry date photo...");
        const processed = await preprocessImageForOcr(state.expiryFile);
        const res = await Tesseract.recognize(processed, "eng");
        const text = res && res.data ? res.data.text || "" : "";
        const conf = res && res.data && typeof res.data.confidence === "number"
          ? res.data.confidence
          : null;
        if (conf !== null) confidences.push(conf);
        expiryInfo = extractExpiryDate(text);
      }

      const avgConfidence =
        confidences.length > 0
          ? confidences.reduce((a, b) => a + b, 0) / confidences.length
          : null;

      renderReview({ nameCandidates, expiryInfo, avgConfidence });
    } catch (err) {
      showScannerError(
        err && err.message
          ? err.message
          : "Unable to scan the uploaded photo. You can still enter details manually."
      );
    } finally {
      setProgress(false);
    }
  }

  function applyExtractedDetails() {
    const reviewName = document.getElementById("scan-review-name").value.trim();
    const reviewExpiry = document.getElementById("scan-review-expiry").value.trim();
    const nameField = document.getElementById("med-name");
    const expiryField = document.getElementById("med-expiry");

    if (!reviewName && !reviewExpiry) {
      showScannerError("Enter a medicine name or expiry date in the review fields first.");
      return;
    }

    if (reviewExpiry && !/^\d{4}-\d{2}-\d{2}$/.test(reviewExpiry)) {
      showScannerError("Expiry date must be a valid full date (YYYY-MM-DD).");
      return;
    }

    const willOverwriteName =
      Boolean(reviewName) &&
      nameField.value.trim() !== "" &&
      nameField.value.trim() !== reviewName;
    const willOverwriteExpiry =
      Boolean(reviewExpiry) &&
      expiryField.value.trim() !== "" &&
      expiryField.value.trim() !== reviewExpiry;

    if (willOverwriteName || willOverwriteExpiry) {
      const ok = global.confirm(
        "Replace the values you already entered in the Add Medicine form with the scanned details?"
      );
      if (!ok) return;
    }

    if (reviewName) nameField.value = reviewName;
    if (reviewExpiry) expiryField.value = reviewExpiry;

    showScannerError("");
    if (typeof MedMateApp !== "undefined" && typeof MedMateApp.toast === "function") {
      MedMateApp.toast("Extracted details applied. Review and save your medicine.", "success");
    }
    const qtyField = document.getElementById("med-quantity");
    if (qtyField && !qtyField.value) qtyField.focus();
  }

  function reset() {
    clearSlot("name");
    clearSlot("expiry");
    showScannerError("");
    setProgress(false);
    hideReview();
  }

  function setVisible(show) {
    const section = document.getElementById("medicine-scanner-section");
    if (section) section.classList.toggle("hidden", !show);
    if (!show) reset();
  }

  function bind() {
    if (state.bound) return;
    state.bound = true;

    ["name", "expiry"].forEach((slot) => {
      const input = document.getElementById(`scan-${slot}-input`);
      const replaceBtn = document.getElementById(`scan-${slot}-replace`);
      const removeBtn = document.getElementById(`scan-${slot}-remove`);
      const dropEl = document.getElementById(`scan-${slot}-drop`);

      input?.addEventListener("change", (e) => {
        const file = e.target.files && e.target.files[0];
        if (file) handleFileSelected(slot, file);
      });

      replaceBtn?.addEventListener("click", () => input?.click());
      removeBtn?.addEventListener("click", () => {
        clearSlot(slot);
        showScannerError("");
      });

      /* Support drag-and-drop cleanly. */
      dropEl?.addEventListener("dragover", (e) => {
        e.preventDefault();
        dropEl.classList.add("drag-over");
      });
      dropEl?.addEventListener("dragleave", () => {
        dropEl.classList.remove("drag-over");
      });
      dropEl?.addEventListener("drop", (e) => {
        e.preventDefault();
        dropEl.classList.remove("drag-over");
        const file = e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files[0];
        if (file) handleFileSelected(slot, file);
      });
    });

    document.getElementById("scanner-run-btn")?.addEventListener("click", runScan);
    document.getElementById("scan-use-btn")?.addEventListener("click", applyExtractedDetails);
    document.getElementById("scan-edit-btn")?.addEventListener("click", () => {
      document.getElementById("scan-review-name")?.focus();
    });
    document.getElementById("scan-again-btn")?.addEventListener("click", () => {
      hideReview();
      showScannerError("");
      document.getElementById("scanner-run-btn")?.focus();
    });
  }

  global.MedMateScanner = {
    bind,
    reset,
    setVisible,
  };
})(typeof window !== "undefined" ? window : globalThis);
