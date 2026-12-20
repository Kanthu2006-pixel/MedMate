/* MedMate Dashboard View */

const DashboardPage = (() => {
  const { escapeHtml, formatDaysUntilExpiry, expiryBadgeClass, doseBadgeClass } = MedMateAPI;

  async function render(container) {
    container.innerHTML = MedMateApp.loadingHtml("Loading dashboard metrics...");

    try {
      const [dashboard, upcoming, expiry, summary] = await Promise.all([
        MedMateAPI.getDashboard(),
        MedMateAPI.getUpcomingDoses(),
        MedMateAPI.getExpiry(7),
        MedMateAPI.getExpirySummary(7),
      ]);

      MedMateApp.setHeaderDate(dashboard.reference_date);

      const statCards = [
        { label: "Total Medicines", value: dashboard.total_medicines, tone: "tone-primary", icon: iconPill() },
        { label: "Active Medicines", value: dashboard.active_medicines, tone: "tone-success", icon: iconCheckCircle() },
        { label: "Expired Medicines", value: dashboard.expired_medicines, tone: "tone-danger", icon: iconAlert() },
        { label: "Near-Expiry (≤7 days)", value: dashboard.near_expiry_medicines, tone: "tone-warning", icon: iconClock() },
        { label: "Today's Scheduled Doses", value: dashboard.todays_scheduled_doses, tone: "tone-secondary", icon: iconCalendar() },
        { label: "Taken Doses", value: dashboard.taken_doses, tone: "tone-success", icon: iconCheck() },
        { label: "Pending Doses", value: dashboard.pending_doses, tone: "tone-warning", icon: iconClock() },
        { label: "Missed Doses", value: dashboard.missed_doses, tone: "tone-danger", icon: iconXCircle() },
        { label: "Upcoming Reminders", value: dashboard.upcoming_reminders, tone: "tone-secondary", icon: iconBell() },
      ];

      const total = summary.total || 0;
      const validPct = total > 0 ? Math.round((summary.valid / total) * 100) : 0;
      const nearPct = total > 0 ? Math.round((summary.near_expiry / total) * 100) : 0;
      const expiredPct = total > 0 ? Math.max(0, 100 - validPct - nearPct) : 0;

      const upcomingList = (upcoming.doses || []).slice(0, 5);
      const alertMeds = (expiry.medicines || [])
        .filter((m) => m.expiry_status === "Expired" || m.expiry_status === "Near Expiry")
        .slice(0, 5);

      container.innerHTML = `
        <div class="stats-grid">
          ${statCards
            .map(
              (c) => `
            <div class="stat-card">
              <div>
                <div class="stat-label">${escapeHtml(c.label)}</div>
                <div class="stat-value">${escapeHtml(c.value)}</div>
              </div>
              <div class="stat-icon ${c.tone}">${c.icon}</div>
            </div>`
            )
            .join("")}
        </div>

        <div class="grid-2">
          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Upcoming Doses</h2>
                <p class="card-subtitle">Your next scheduled doses in chronological order.</p>
              </div>
              <button class="btn btn-secondary btn-sm" type="button" data-nav="doses">View All</button>
            </div>
            ${
              upcomingList.length === 0
                ? `<div class="state-box"><p>No pending doses scheduled right now.</p></div>`
                : `<div class="simple-list">
                    ${upcomingList
                      .map(
                        (d) => `
                      <div class="simple-list-item">
                        <div class="simple-list-main">
                          <div class="cell-primary">${escapeHtml(d.medicine_name || `Medicine #${d.medicine_id}`)}</div>
                          <div class="cell-muted">${escapeHtml(d.scheduled_date_time)}${d.dosage_description ? ` &middot; ${escapeHtml(d.dosage_description)}` : ""}</div>
                        </div>
                        <span class="badge ${doseBadgeClass(d.status)}">${escapeHtml(d.status)}</span>
                      </div>`
                      )
                      .join("")}
                  </div>`
            }
          </div>

          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Recent Expiry Alerts</h2>
                <p class="card-subtitle">Medicines needing attention soonest.</p>
              </div>
              <button class="btn btn-secondary btn-sm" type="button" data-nav="expiry">Expiry Report</button>
            </div>
            ${
              alertMeds.length === 0
                ? `<div class="state-box"><p>No expired or near-expiry medicines found.</p></div>`
                : `<div class="simple-list">
                    ${alertMeds
                      .map(
                        (m) => `
                      <div class="simple-list-item">
                        <div class="simple-list-main">
                          <div class="cell-primary">${escapeHtml(m.medicine_name)}</div>
                          <div class="cell-muted">Expiry: ${escapeHtml(m.expiry_date)} &middot; ${escapeHtml(formatDaysUntilExpiry(m.days_until_expiry))}</div>
                        </div>
                        <span class="badge ${expiryBadgeClass(m.expiry_status)}">${escapeHtml(m.expiry_status)}</span>
                      </div>`
                      )
                      .join("")}
                  </div>`
            }
          </div>
        </div>

        <div class="grid-2">
          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Medicine Status Summary</h2>
                <p class="card-subtitle">Shelf-life distribution across ${escapeHtml(total)} medicine${total === 1 ? "" : "s"}</p>
              </div>
            </div>
            <div class="card-body">
              <div class="status-bar" aria-label="Medicine expiry status bar">
                <div class="status-bar-seg seg-success" style="width:${validPct}%"></div>
                <div class="status-bar-seg seg-warning" style="width:${nearPct}%"></div>
                <div class="status-bar-seg seg-danger" style="width:${expiredPct}%"></div>
              </div>
              <div class="legend-row">
                <span class="legend-item"><span class="legend-dot seg-success"></span>Valid: <strong>${escapeHtml(summary.valid)}</strong></span>
                <span class="legend-item"><span class="legend-dot seg-warning"></span>Near Expiry: <strong>${escapeHtml(summary.near_expiry)}</strong></span>
                <span class="legend-item"><span class="legend-dot seg-danger"></span>Expired: <strong>${escapeHtml(summary.expired)}</strong></span>
              </div>
            </div>
          </div>

          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Quick Actions</h2>
                <p class="card-subtitle">Jump directly to common MedMate workflows</p>
              </div>
            </div>
            <div class="card-body">
              <div class="quick-actions">
                <button class="btn btn-primary" type="button" id="dash-add-med">+ Add Medicine</button>
                <button class="btn btn-secondary" type="button" data-nav="doses">Schedule Dose</button>
                <button class="btn btn-secondary" type="button" data-nav="missed">Check Missed Doses</button>
                <button class="btn btn-secondary" type="button" data-nav="history">View History</button>
              </div>
            </div>
          </div>
        </div>
      `;

      container.querySelectorAll("[data-nav]").forEach((btn) => {
        btn.addEventListener("click", () => MedMateApp.navigate(btn.dataset.nav));
      });

      const addBtn = container.querySelector("#dash-add-med");
      if (addBtn) {
        addBtn.addEventListener("click", () => MedicinesPage.openAddModal());
      }
    } catch (err) {
      container.innerHTML = MedMateApp.errorHtml(err.message);
    }
  }

  function iconPill() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M10.5 20.5 3.5 13.5a4.95 4.95 0 1 1 7-7l7 7a4.95 4.95 0 1 1-7 7Z"/><path d="m8.5 8.5 7 7"/></svg>`;
  }
  function iconCheckCircle() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="m9 12 2 2 4-4"/></svg>`;
  }
  function iconAlert() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3Z"/><path d="M12 9v4M12 17h.01"/></svg>`;
  }
  function iconClock() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="M12 6v6l4 2"/></svg>`;
  }
  function iconCalendar() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><rect x="3" y="4" width="18" height="18" rx="2"/><path d="M16 2v4M8 2v4M3 10h18"/></svg>`;
  }
  function iconCheck() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M20 6 9 17l-5-5"/></svg>`;
  }
  function iconXCircle() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><circle cx="12" cy="12" r="10"/><path d="m15 9-6 6M9 9l6 6"/></svg>`;
  }
  function iconBell() {
    return `<svg viewBox="0 0 24 24" width="20" height="20" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M18 8A6 6 0 0 0 6 8c0 7-3 9-3 9h18s-3-2-3-9"/><path d="M13.73 21a2 2 0 0 1-3.46 0"/></svg>`;
  }

  return { render };
})();
