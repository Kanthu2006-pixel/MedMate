/* MedMate Medicine Inventory View */

const MedicinesPage = (() => {
  const { escapeHtml, formatDaysUntilExpiry, expiryBadgeClass } = MedMateAPI;

  let currentSearch = "";
  let pendingDeleteId = null;
  let modalBound = false;
  let searchTimer = null;

  function bindGlobalModals() {
    if (modalBound) return;
    modalBound = true;

    const form = document.getElementById("medicine-form");
    if (form) {
      form.addEventListener("submit", handleFormSubmit);
    }

    const confirmDeleteBtn = document.getElementById("confirm-delete-btn");
    if (confirmDeleteBtn) {
      confirmDeleteBtn.addEventListener("click", handleConfirmDelete);
    }

    if (typeof MedMateScanner !== "undefined") {
      MedMateScanner.bind();
    }
  }

  function showFormError(msg) {
    const el = document.getElementById("medicine-form-error");
    if (!el) return;
    if (msg) {
      el.textContent = msg;
      el.classList.remove("hidden");
    } else {
      el.textContent = "";
      el.classList.add("hidden");
    }
  }

  function openAddModal() {
    bindGlobalModals();
    document.getElementById("medicine-modal-title").textContent = "Add Medicine";
    document.getElementById("medicine-submit-btn").textContent = "Add Medicine";
    document.getElementById("med-edit-id").value = "";
    document.getElementById("med-name").value = "";
    document.getElementById("med-quantity").value = "";
    document.getElementById("med-expiry").value = "";
    document.getElementById("med-dosage").value = "";
    document.getElementById("med-notes").value = "";
    showFormError("");
    if (typeof MedMateScanner !== "undefined") {
      MedMateScanner.reset();
      MedMateScanner.setVisible(true);
    }
    MedMateApp.openModal("medicine-modal");
    document.getElementById("med-name").focus();
  }

  async function openEditModal(id) {
    bindGlobalModals();
    showFormError("");
    try {
      const med = await MedMateAPI.getMedicineById(id);
      document.getElementById("medicine-modal-title").textContent = "Edit Medicine";
      document.getElementById("medicine-submit-btn").textContent = "Save Changes";
      document.getElementById("med-edit-id").value = String(med.medicine_id);
      document.getElementById("med-name").value = med.medicine_name || "";
      document.getElementById("med-quantity").value = String(med.quantity ?? 0);
      document.getElementById("med-expiry").value = med.expiry_date || "";
      document.getElementById("med-dosage").value = med.dosage_description || "";
      document.getElementById("med-notes").value = med.notes || "";
      if (typeof MedMateScanner !== "undefined") {
        MedMateScanner.setVisible(false);
      }
      MedMateApp.openModal("medicine-modal");
      document.getElementById("med-name").focus();
    } catch (err) {
      MedMateApp.toast(err.message, "error");
    }
  }

  function openDeleteModal(id, name) {
    bindGlobalModals();
    pendingDeleteId = id;
    document.getElementById("delete-modal-message").textContent =
      `Are you sure you want to delete "${name}"? Related scheduled doses and history records will also be removed.`;
    MedMateApp.openModal("delete-modal");
  }

  function isValidIsoDate(str) {
    if (!/^\d{4}-\d{2}-\d{2}$/.test(str)) return false;
    const [y, m, d] = str.split("-").map(Number);
    const dt = new Date(y, m - 1, d);
    return dt.getFullYear() === y && dt.getMonth() === m - 1 && dt.getDate() === d;
  }

  async function handleFormSubmit(e) {
    e.preventDefault();
    showFormError("");

    const editId = document.getElementById("med-edit-id").value.trim();
    const medicine_name = document.getElementById("med-name").value.trim();
    const quantityRaw = document.getElementById("med-quantity").value.trim();
    const expiry_date = document.getElementById("med-expiry").value.trim();
    const dosage_description = document.getElementById("med-dosage").value.trim();
    const notes = document.getElementById("med-notes").value.trim();

    if (!medicine_name) {
      showFormError("Medicine name is required.");
      return;
    }
    const quantity = Number(quantityRaw);
    if (quantityRaw === "" || !Number.isInteger(quantity) || quantity < 0) {
      showFormError("Quantity must be a non-negative whole number.");
      return;
    }
    if (!isValidIsoDate(expiry_date)) {
      showFormError("Please enter a valid expiry date in YYYY-MM-DD format.");
      return;
    }

    const submitBtn = document.getElementById("medicine-submit-btn");
    submitBtn.disabled = true;

    try {
      const payload = { medicine_name, quantity, expiry_date, dosage_description, notes };
      if (editId) {
        await MedMateAPI.updateMedicine(Number(editId), payload);
        MedMateApp.toast("Medicine updated successfully.", "success");
      } else {
        await MedMateAPI.createMedicine(payload);
        MedMateApp.toast("Medicine added successfully.", "success");
      }
      if (typeof MedMateScanner !== "undefined") {
        MedMateScanner.reset();
      }
      MedMateApp.closeModal("medicine-modal");
      await MedMateApp.refreshCurrentPage();
    } catch (err) {
      showFormError(err.message);
    } finally {
      submitBtn.disabled = false;
    }
  }

  async function handleConfirmDelete() {
    if (pendingDeleteId === null) return;
    const btn = document.getElementById("confirm-delete-btn");
    btn.disabled = true;

    try {
      await MedMateAPI.deleteMedicine(pendingDeleteId);
      pendingDeleteId = null;
      MedMateApp.closeModal("delete-modal");
      MedMateApp.toast("Medicine deleted.", "success");
      await MedMateApp.refreshCurrentPage();
    } catch (err) {
      MedMateApp.toast(err.message, "error");
    } finally {
      btn.disabled = false;
    }
  }

  function renderTableContent(tableContainer, medicines, searchQuery) {
    if (medicines.length === 0) {
      const msg = searchQuery
        ? `No medicines matched "${escapeHtml(searchQuery)}".`
        : "No medicines yet. Click \"+ Add Medicine\" to add your first record.";
      tableContainer.innerHTML = `<div class="state-box"><p>${msg}</p></div>`;
      return;
    }

    tableContainer.innerHTML = `
      <div class="table-wrap">
        <table>
          <thead>
            <tr>
              <th>ID</th>
              <th>Medicine</th>
              <th>Quantity</th>
              <th>Dosage</th>
              <th>Expiry Date</th>
              <th>Status</th>
              <th>Actions</th>
            </tr>
          </thead>
          <tbody>
            ${medicines
              .map(
                (m) => `
              <tr>
                <td class="cell-muted cell-nowrap">#${escapeHtml(m.medicine_id)}</td>
                <td>
                  <div class="cell-primary">${escapeHtml(m.medicine_name)}</div>
                  ${m.notes ? `<div class="cell-muted">${escapeHtml(m.notes)}</div>` : ""}
                </td>
                <td class="cell-nowrap">${escapeHtml(m.quantity)}</td>
                <td>${escapeHtml(m.dosage_description || "—")}</td>
                <td class="cell-nowrap">
                  <div>${escapeHtml(m.expiry_date)}</div>
                  <div class="cell-muted">${escapeHtml(formatDaysUntilExpiry(m.days_until_expiry))}</div>
                </td>
                <td><span class="badge ${expiryBadgeClass(m.expiry_status)}">${escapeHtml(m.expiry_status)}</span></td>
                <td>
                  <div class="td-actions">
                    <button class="btn btn-secondary btn-sm" type="button" data-edit-id="${escapeHtml(m.medicine_id)}">Edit</button>
                    <button class="btn btn-ghost-danger btn-sm" type="button" data-delete-id="${escapeHtml(m.medicine_id)}" data-delete-name="${escapeHtml(m.medicine_name)}">Delete</button>
                  </div>
                </td>
              </tr>`
              )
              .join("")}
          </tbody>
        </table>
      </div>
    `;

    tableContainer.querySelectorAll("[data-edit-id]").forEach((btn) => {
      btn.addEventListener("click", () => openEditModal(Number(btn.dataset.editId)));
    });
    tableContainer.querySelectorAll("[data-delete-id]").forEach((btn) => {
      btn.addEventListener("click", () =>
        openDeleteModal(Number(btn.dataset.deleteId), btn.dataset.deleteName)
      );
    });
  }

  async function loadMedicinesInto(tableContainer, countEl, search) {
    if (!tableContainer || !tableContainer.isConnected) return;
    tableContainer.innerHTML = MedMateApp.loadingHtml("Loading medicines...");
    try {
      const res = await MedMateAPI.getMedicines(search);
      if (!tableContainer.isConnected) return;
      const list = res.medicines || [];
      if (countEl && countEl.isConnected) {
        countEl.textContent = `${list.length} record${list.length === 1 ? "" : "s"}`;
      }
      renderTableContent(tableContainer, list, search);
    } catch (err) {
      if (tableContainer.isConnected) {
        tableContainer.innerHTML = MedMateApp.errorHtml(err.message);
      }
    }
  }

  async function render(container) {
    bindGlobalModals();
    clearTimeout(searchTimer);

    container.innerHTML = `
      <div class="toolbar">
        <div class="search-box">
          <svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="11" cy="11" r="8"/><path d="m21 21-4.3-4.3"/></svg>
          <input id="medicine-search-input" type="search" value="${escapeHtml(currentSearch)}" placeholder="Search medicines by name..." aria-label="Search medicines by name" />
        </div>
        <button id="add-medicine-btn" class="btn btn-primary" type="button">+ Add Medicine</button>
      </div>

      <div class="card">
        <div class="card-header">
          <div>
            <h2 class="card-title">Medicine Inventory</h2>
            <p class="card-subtitle">Manage your medicines, dosages and expiry dates.</p>
          </div>
          <span id="medicine-count" class="badge badge-info">0 records</span>
        </div>
        <div id="medicines-table-container"></div>
      </div>
    `;

    const tableContainer = container.querySelector("#medicines-table-container");
    const countEl = container.querySelector("#medicine-count");
    const searchInput = container.querySelector("#medicine-search-input");
    const addBtn = container.querySelector("#add-medicine-btn");

    addBtn.addEventListener("click", openAddModal);

    searchInput.addEventListener("input", () => {
      currentSearch = searchInput.value;
      clearTimeout(searchTimer);
      searchTimer = setTimeout(() => {
        loadMedicinesInto(tableContainer, countEl, currentSearch);
      }, 220);
    });

    searchInput.addEventListener("search", () => {
      if (searchInput.value !== currentSearch || searchInput.value === "") {
        currentSearch = searchInput.value;
        clearTimeout(searchTimer);
        loadMedicinesInto(tableContainer, countEl, currentSearch);
      }
    });

    await loadMedicinesInto(tableContainer, countEl, currentSearch);
  }

  return { render, openAddModal };
})();
