/* MedMate Dose History View */

const HistoryPage = (() => {
  const { escapeHtml, doseBadgeClass } = MedMateAPI;

  async function render(container) {
    container.innerHTML = MedMateApp.loadingHtml("Loading dose history...");

    try {
      const [historyRes, medsRes] = await Promise.all([
        MedMateAPI.getHistory(),
        MedMateAPI.getMedicines(),
      ]);

      const medNames = new Map();
      (medsRes.medicines || []).forEach((m) => {
        medNames.set(m.medicine_id, m.medicine_name);
      });

      const entries = (historyRes.history || []).slice().reverse();

      container.innerHTML = `
        <div class="card">
          <div class="card-header">
            <div>
              <h2 class="card-title">Dose History Timeline</h2>
              <p class="card-subtitle">Most recent taken and missed medication activity.</p>
            </div>
            <span class="badge badge-info">${escapeHtml(entries.length)} event${entries.length === 1 ? "" : "s"}</span>
          </div>
          ${
            entries.length === 0
              ? `<div class="state-box"><p>No dose history yet. Mark a scheduled dose as taken or check missed doses to record history.</p></div>`
              : `<div class="timeline">
                  ${entries
                    .map((h) => {
                      const medLabel = medNames.get(h.medicine_id) || `Medicine #${h.medicine_id}`;
                      const dotClass = h.status === "Taken" ? "seg-success" : "seg-danger";
                      return `
                      <div class="timeline-item">
                        <div class="timeline-dot ${dotClass}"></div>
                        <div>
                          <div class="cell-primary">${escapeHtml(medLabel)} <span class="cell-muted" style="font-weight:400;">&middot; Dose #${escapeHtml(h.dose_id)}</span></div>
                          <div class="timeline-meta">Scheduled: <strong>${escapeHtml(h.scheduled_date_time)}</strong> &middot; Recorded: <strong>${escapeHtml(h.recorded_date_time)}</strong></div>
                          ${h.note ? `<div class="timeline-meta">${escapeHtml(h.note)}</div>` : ""}
                        </div>
                        <div class="timeline-status">
                          <span class="badge ${doseBadgeClass(h.status)}">${escapeHtml(h.status)}</span>
                        </div>
                      </div>`;
                    })
                    .join("")}
                </div>`
          }
        </div>
      `;
    } catch (err) {
      container.innerHTML = MedMateApp.errorHtml(err.message);
    }
  }

  return { render };
})();
