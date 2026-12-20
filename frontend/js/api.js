/* MedMate API Service — Single source of truth for backend requests & session token */

const MedMateAPI = (() => {
  const configuredUrl =
    typeof window !== "undefined" && typeof window.MEDMATE_API_BASE_URL === "string"
      ? window.MEDMATE_API_BASE_URL.trim().replace(/\/+$/, "")
      : "";
  const BASE_URL = configuredUrl || "http://127.0.0.1:8080";
  const TOKEN_STORAGE_KEY = "medmate_session_token";
  const OFFLINE_MESSAGE =
    "MedMate server is not running. Start the server and try again.";
  const SAFETY_ADVISORY =
    "Do not take an extra or double dose. Follow your prescribed instructions or consult a healthcare professional.";

  class ApiError extends Error {
    constructor(message, status = 0, isNetworkError = false) {
      super(message);
      this.name = "ApiError";
      this.status = status;
      this.isNetworkError = isNetworkError;
    }
  }

  /* Only store the opaque random session token (never passwords or user IDs).
   * sessionStorage survives page refreshes within the session and clears on close.
   */
  function getSessionToken() {
    try {
      return sessionStorage.getItem(TOKEN_STORAGE_KEY) || "";
    } catch (_err) {
      return "";
    }
  }

  function setSessionToken(token) {
    try {
      if (token) {
        sessionStorage.setItem(TOKEN_STORAGE_KEY, token);
      } else {
        sessionStorage.removeItem(TOKEN_STORAGE_KEY);
      }
    } catch (_err) {
      /* Ignore storage restrictions */
    }
  }

  function clearSessionToken() {
    setSessionToken("");
  }

  async function request(path, options = {}) {
    const config = {
      method: options.method || "GET",
      headers: {},
    };

    const token = getSessionToken();
    if (token) {
      config.headers["Authorization"] = `Bearer ${token}`;
    }

    if (options.body !== undefined) {
      config.headers["Content-Type"] = "application/json";
      config.body = JSON.stringify(options.body);
    }

    let response;
    try {
      response = await fetch(`${BASE_URL}${path}`, config);
    } catch (_err) {
      if (typeof MedMateApp !== "undefined" && typeof MedMateApp.setBackendStatus === "function") {
        MedMateApp.setBackendStatus(false);
      }
      throw new ApiError(OFFLINE_MESSAGE, 0, true);
    }

    if (typeof MedMateApp !== "undefined" && typeof MedMateApp.setBackendStatus === "function") {
      MedMateApp.setBackendStatus(true);
    }

    let data = null;
    const text = await response.text();
    if (text) {
      try {
        data = JSON.parse(text);
      } catch (_parseErr) {
        if (!response.ok) {
          throw new ApiError(`Server returned status ${response.status}`, response.status);
        }
        throw new ApiError("Received invalid response from MedMate server.", response.status);
      }
    }

    if (!response.ok) {
      if (response.status === 401 && !options.skipAuthRedirect) {
        clearSessionToken();
        if (typeof MedMateApp !== "undefined" && typeof MedMateApp.handleUnauthorized === "function") {
          MedMateApp.handleUnauthorized();
        }
      }
      const msg = (data && data.error) ? data.error : `Request failed (status ${response.status})`;
      throw new ApiError(msg, response.status);
    }

    return data;
  }

  /* HTML escaping helper to prevent XSS with user-entered text. */
  function escapeHtml(value) {
    return String(value ?? "")
      .replace(/&/g, "&amp;")
      .replace(/</g, "&lt;")
      .replace(/>/g, "&gt;")
      .replace(/"/g, "&quot;")
      .replace(/'/g, "&#39;");
  }

  function formatDaysUntilExpiry(days) {
    if (days < 0) {
      const abs = Math.abs(days);
      return `${abs} day${abs === 1 ? "" : "s"} overdue`;
    }
    if (days === 0) return "Expires today";
    return `${days} day${days === 1 ? "" : "s"} left`;
  }

  function expiryBadgeClass(status) {
    const s = String(status || "").toLowerCase();
    if (s === "expired") return "badge-expired";
    if (s === "near expiry") return "badge-near";
    return "badge-valid";
  }

  function doseBadgeClass(status) {
    const s = String(status || "").toLowerCase();
    if (s === "taken") return "badge-taken";
    if (s === "missed") return "badge-missed";
    return "badge-pending";
  }

  return {
    BASE_URL,
    OFFLINE_MESSAGE,
    SAFETY_ADVISORY,
    ApiError,
    getSessionToken,
    setSessionToken,
    clearSessionToken,
    escapeHtml,
    formatDaysUntilExpiry,
    expiryBadgeClass,
    doseBadgeClass,

    /* Authentication */
    register: (payload) =>
      request("/api/auth/register", { method: "POST", body: payload, skipAuthRedirect: true }),
    login: (payload) =>
      request("/api/auth/login", { method: "POST", body: payload, skipAuthRedirect: true }),
    logout: () =>
      request("/api/auth/logout", { method: "POST", body: {}, skipAuthRedirect: true }),
    getMe: () => request("/api/auth/me", { skipAuthRedirect: true }),

    /* Health */
    getHealth: () => request("/api/health", { skipAuthRedirect: true }),

    /* Medicines */
    getMedicines: (search = "") => {
      const trimmed = String(search || "").trim();
      const qs = trimmed ? `?search=${encodeURIComponent(trimmed)}` : "";
      return request(`/api/medicines${qs}`);
    },
    getMedicineById: (id) => request(`/api/medicines/${encodeURIComponent(id)}`),
    createMedicine: (payload) => request("/api/medicines", { method: "POST", body: payload }),
    updateMedicine: (id, payload) =>
      request(`/api/medicines/${encodeURIComponent(id)}`, { method: "PUT", body: payload }),
    deleteMedicine: (id) => request(`/api/medicines/${encodeURIComponent(id)}`, { method: "DELETE" }),

    /* Expiry */
    getExpiry: (thresholdDays = 7) =>
      request(`/api/expiry?threshold=${encodeURIComponent(thresholdDays)}`),
    getExpirySummary: (thresholdDays = 7) =>
      request(`/api/expiry/summary?threshold=${encodeURIComponent(thresholdDays)}`),

    /* Doses & Reminders */
    getDoses: () => request("/api/doses"),
    getUpcomingDoses: () => request("/api/doses/upcoming"),
    getMissedDoses: () => request("/api/doses/missed"),
    createDose: (payload) => request("/api/doses", { method: "POST", body: payload }),
    markDoseTaken: (doseId) =>
      request(`/api/doses/${encodeURIComponent(doseId)}/taken`, { method: "PUT", body: {} }),
    getReminders: () => request("/api/reminders"),

    /* Dashboard & History */
    getDashboard: () => request("/api/dashboard"),
    getHistory: () => request("/api/history"),
  };
})();
