/* MedMate Settings & System Status View */

const SettingsPage = (() => {
  const { escapeHtml } = MedMateAPI;

  async function render(container) {
    container.innerHTML = MedMateApp.loadingHtml("Checking system status...");

    let health = null;
    let errorMsg = "";

    try {
      health = await MedMateAPI.getHealth();
    } catch (err) {
      errorMsg = err.message;
    }

    const connected = Boolean(health && health.status === "ok");
    const databaseAvailable = Boolean(health && health.sqlite_connected);

    container.innerHTML = `
      <div class="grid-2">
        <div class="card">
          <div class="card-header">
            <div>
              <h2 class="card-title">Application Information</h2>
              <p class="card-subtitle">About this medication management application.</p>
            </div>
          </div>
          <div class="card-body">
            <div class="kv-list">
              <div class="kv-row">
                <span class="kv-key">Application Name</span>
                <span class="kv-val">MedMate</span>
              </div>
              <div class="kv-row">
                <span class="kv-key">Description</span>
                <span class="kv-val">Medication Expiry and Missed Dose Prevention System</span>
              </div>
              <div class="kv-row">
                <span class="kv-key">Purpose</span>
                <span class="kv-val">Track medicines, expiry dates, scheduled doses, and medication history.</span>
              </div>
            </div>
          </div>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <h2 class="card-title">System Status</h2>
              <p class="card-subtitle">Check service and record storage availability.</p>
            </div>
            <button id="settings-recheck-btn" class="btn btn-secondary btn-sm" type="button">Check Connection</button>
          </div>
          <div class="card-body">
            ${
              errorMsg
                ? `<div class="alert alert-danger" role="alert"><span>${escapeHtml(errorMsg)}</span></div>`
                : ""
            }
            <div class="kv-list">
              <div class="kv-row">
                <span class="kv-key">Service Connection</span>
                <span class="kv-val">
                  <span class="badge ${connected ? "badge-online" : "badge-offline"}">${connected ? "Connected" : "Offline"}</span>
                </span>
              </div>
              <div class="kv-row">
                <span class="kv-key">Database Availability</span>
                <span class="kv-val">
                  <span class="badge ${databaseAvailable ? "badge-online" : "badge-offline"}">${databaseAvailable ? "Available" : "Unavailable"}</span>
                </span>
              </div>
              <div class="kv-row">
                <span class="kv-key">Last Checked</span>
                <span class="kv-val">${escapeHtml(health ? health.server_time : "—")}</span>
              </div>
            </div>
          </div>
        </div>
      </div>

      <div class="card">
        <div class="card-header">
          <h2 class="card-title">Medication Safety Reminder</h2>
        </div>
        <div class="card-body">
          <p class="text-body">${escapeHtml(MedMateAPI.SAFETY_ADVISORY)}</p>
        </div>
      </div>
    `;

    const recheckBtn = container.querySelector("#settings-recheck-btn");
    if (recheckBtn) {
      recheckBtn.addEventListener("click", () => render(container));
    }
  }

  return { render };
})();
