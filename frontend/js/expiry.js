/* MedMate Expiry Alerts View */

const ExpiryPage = (() => {
  const { escapeHtml, formatDaysUntilExpiry, expiryBadgeClass } = MedMateAPI;

  let thresholdDays = 7;

  async function render(container) {
    container.innerHTML = MedMateApp.loadingHtml("Checking expiry dates...");

    try {
      const [summary, report] = await Promise.all([
        MedMateAPI.getExpirySummary(thresholdDays),
        MedMateAPI.getExpiry(thresholdDays),
      ]);

      const meds = report.medicines || [];
      const expiredCount = summary.expired || 0;

      container.innerHTML = `
        <div class="toolbar">
          <div class="cell-muted">Reference date: <strong>${escapeHtml(report.reference_date)}</strong></div>
          <div class="threshold-control">
            <label for="expiry-threshold-select">Near-expiry window:</label>
            <select id="expiry-threshold-select">
              <option value="7" ${thresholdDays === 7 ? "selected" : ""}>7 days</option>
              <option value="14" ${thresholdDays === 14 ? "selected" : ""}>14 days</option>
              <option value="30" ${thresholdDays === 30 ? "selected" : ""}>30 days</option>
              <option value="60" ${thresholdDays === 60 ? "selected" : ""}>60 days</option>
            </select>
          </div>
        </div>

        ${
          expiredCount > 0
            ? `<div class="alert alert-danger" role="alert">
                <svg viewBox="0 0 24 24" width="18" height="18" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3Z"/><path d="M12 9v4M12 17h.01"/></svg>
                <span><strong>${escapeHtml(expiredCount)} expired medicine${expiredCount === 1 ? "" : "s"} detected.</strong> Do not use expired medication. Check package labeling and follow safe disposal guidelines or consult a pharmacist.</span>
              </div>`
            : ""
        }

        <div class="grid-3">
          <div class="stat-card">
            <div>
              <div class="stat-label">Expired</div>
              <div class="stat-value">${escapeHtml(summary.expired)}</div>
            </div>
            <div class="stat-icon tone-danger">
              <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="12" r="10"/><path d="m15 9-6 6M9 9l6 6"/></svg>
            </div>
          </div>
          <div class="stat-card">
            <div>
              <div class="stat-label">Near Expiry (≤${escapeHtml(thresholdDays)} days)</div>
              <div class="stat-value">${escapeHtml(summary.near_expiry)}</div>
            </div>
            <div class="stat-icon tone-warning">
              <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="12" r="10"/><path d="M12 6v6l4 2"/></svg>
            </div>
          </div>
          <div class="stat-card">
            <div>
              <div class="stat-label">Safe / Valid</div>
              <div class="stat-value">${escapeHtml(summary.valid)}</div>
            </div>
            <div class="stat-icon tone-success">
              <svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round"><circle cx="12" cy="12" r="10"/><path d="m9 12 2 2 4-4"/></svg>
            </div>
          </div>
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <h2 class="card-title">Sorted Expiry Schedule</h2>
              <p class="card-subtitle">Ordered with the nearest expiry dates first.</p>
            </div>
            <span class="badge badge-info">${escapeHtml(meds.length)} item${meds.length === 1 ? "" : "s"}</span>
          </div>
          ${
            meds.length === 0
              ? `<div class="state-box"><p>No medicines recorded yet. Add medicines to monitor expiry alerts.</p></div>`
              : `<div class="table-wrap">
                  <table>
                    <thead>
                      <tr>
                        <th>Medicine</th>
                        <th>Quantity</th>
                        <th>Expiry Date</th>
                        <th>Remaining</th>
                        <th>Status</th>
                      </tr>
                    </thead>
                    <tbody>
                      ${meds
                        .map(
                          (m) => `
                        <tr>
                          <td>
                            <div class="cell-primary">${escapeHtml(m.medicine_name)}</div>
                            <div class="cell-muted">${escapeHtml(m.dosage_description || "—")}</div>
                          </td>
                          <td class="cell-nowrap">${escapeHtml(m.quantity)}</td>
                          <td class="cell-nowrap">${escapeHtml(m.expiry_date)}</td>
                          <td class="cell-nowrap">${escapeHtml(formatDaysUntilExpiry(m.days_until_expiry))}</td>
                          <td><span class="badge ${expiryBadgeClass(m.expiry_status)}">${escapeHtml(m.expiry_status)}</span></td>
                        </tr>`
                        )
                        .join("")}
                    </tbody>
                  </table>
                </div>`
          }
        </div>
      `;

      const select = container.querySelector("#expiry-threshold-select");
      if (select) {
        select.addEventListener("change", () => {
          thresholdDays = Number(select.value) || 7;
          render(container);
        });
      }
    } catch (err) {
      container.innerHTML = MedMateApp.errorHtml(err.message);
    }
  }

  return { render };
})();
