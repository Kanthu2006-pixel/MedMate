/* MedMate Dose Scheduler & Missed Doses Views */

const DosesPage = (() => {
  const { escapeHtml, doseBadgeClass } = MedMateAPI;

  function todayIsoDate() {
    const now = new Date();
    const y = now.getFullYear();
    const m = String(now.getMonth() + 1).padStart(2, "0");
    const d = String(now.getDate()).padStart(2, "0");
    return `${y}-${m}-${d}`;
  }

  function defaultTimePlusHour() {
    const now = new Date(Date.now() + 60 * 60 * 1000);
    const hh = String(now.getHours()).padStart(2, "0");
    const mm = String(now.getMinutes()).padStart(2, "0");
    return `${hh}:${mm}`;
  }

  async function handleMarkTaken(doseId, btn) {
    if (btn) btn.disabled = true;
    try {
      await MedMateAPI.markDoseTaken(doseId);
      MedMateApp.toast(`Dose #${doseId} marked as taken.`, "success");
      await MedMateApp.refreshCurrentPage();
    } catch (err) {
      MedMateApp.toast(err.message, "error");
      if (btn) btn.disabled = false;
    }
  }

  async function renderScheduler(container) {
    container.innerHTML = MedMateApp.loadingHtml("Loading dose schedule...");

    try {
      const [medsRes, upcomingRes, allDosesRes] = await Promise.all([
        MedMateAPI.getMedicines(),
        MedMateAPI.getUpcomingDoses(),
        MedMateAPI.getDoses(),
      ]);

      const meds = medsRes.medicines || [];
      const upcoming = upcomingRes.doses || [];
      const allDoses = allDosesRes.doses || [];

      container.innerHTML = `
        <div class="card stack-gap">
          <div class="card-header">
            <div>
              <h2 class="card-title">Schedule a Dose</h2>
              <p class="card-subtitle">Add a scheduled dose time for any saved medicine.</p>
            </div>
          </div>
          <div class="card-body">
            ${
              meds.length === 0
                ? `<div class="alert alert-info">
                    <span>Add at least one medicine before scheduling a dose.</span>
                  </div>`
                : `<div id="dose-form-error" class="alert alert-danger hidden" role="alert"></div>
                  <form id="dose-schedule-form" class="inline-form" novalidate>
                    <div class="form-group">
                      <label for="dose-med-select">Medicine <span class="required">*</span></label>
                      <select id="dose-med-select" required>
                        <option value="">Select medicine...</option>
                        ${meds
                          .map(
                            (m) =>
                              `<option value="${escapeHtml(m.medicine_id)}">${escapeHtml(m.medicine_name)}${m.expiry_status === "Expired" ? " (Expired)" : ""}</option>`
                          )
                          .join("")}
                      </select>
                    </div>
                    <div class="form-group">
                      <label for="dose-date">Date <span class="required">*</span></label>
                      <input id="dose-date" type="date" value="${todayIsoDate()}" required />
                    </div>
                    <div class="form-group">
                      <label for="dose-time">Time <span class="required">*</span></label>
                      <input id="dose-time" type="time" value="${defaultTimePlusHour()}" required />
                    </div>
                    <div class="inline-form-submit">
                      <button id="dose-submit-btn" class="btn btn-primary" type="submit">Schedule Dose</button>
                    </div>
                  </form>`
            }
          </div>
        </div>

        <div class="card stack-gap">
          <div class="card-header">
            <div>
              <h2 class="card-title">Upcoming Pending Doses</h2>
              <p class="card-subtitle">Scheduled doses coming up soonest.</p>
            </div>
            <span class="badge badge-pending">${escapeHtml(upcoming.length)} pending</span>
          </div>
          ${
            upcoming.length === 0
              ? `<div class="state-box"><p>No pending doses upcoming.</p></div>`
              : `<div class="simple-list">
                  ${upcoming
                    .map(
                      (d) => `
                    <div class="simple-list-item">
                      <div class="simple-list-main">
                        <div class="cell-primary">${escapeHtml(d.medicine_name || `Medicine #${d.medicine_id}`)}</div>
                        <div class="cell-muted">Scheduled: <strong>${escapeHtml(d.scheduled_date_time)}</strong>${d.dosage_description ? ` &middot; ${escapeHtml(d.dosage_description)}` : ""}</div>
                      </div>
                      <button class="btn btn-success btn-sm" type="button" data-take-id="${escapeHtml(d.dose_id)}">Mark as Taken</button>
                    </div>`
                    )
                    .join("")}
                </div>`
          }
        </div>

        <div class="card">
          <div class="card-header">
            <div>
              <h2 class="card-title">All Scheduled Doses</h2>
              <p class="card-subtitle">Pending, taken, and missed medication doses.</p>
            </div>
            <span class="badge badge-info">${escapeHtml(allDoses.length)} total</span>
          </div>
          ${
            allDoses.length === 0
              ? `<div class="state-box"><p>No doses scheduled yet.</p></div>`
              : `<div class="table-wrap">
                  <table>
                    <thead>
                      <tr>
                        <th>Dose ID</th>
                        <th>Medicine</th>
                        <th>Scheduled Time</th>
                        <th>Status</th>
                        <th>Action</th>
                      </tr>
                    </thead>
                    <tbody>
                      ${allDoses
                        .map(
                          (d) => `
                        <tr>
                          <td class="cell-muted cell-nowrap">#${escapeHtml(d.dose_id)}</td>
                          <td>
                            <div class="cell-primary">${escapeHtml(d.medicine_name || `Medicine #${d.medicine_id}`)}</div>
                            <div class="cell-muted">${escapeHtml(d.dosage_description || "—")}</div>
                          </td>
                          <td class="cell-nowrap">${escapeHtml(d.scheduled_date_time)}</td>
                          <td><span class="badge ${doseBadgeClass(d.status)}">${escapeHtml(d.status)}</span></td>
                          <td>
                            ${
                              d.status === "Pending"
                                ? `<button class="btn btn-success btn-sm" type="button" data-take-id="${escapeHtml(d.dose_id)}">Mark as Taken</button>`
                                : `<span class="cell-muted">Completed</span>`
                            }
                          </td>
                        </tr>`
                        )
                        .join("")}
                    </tbody>
                  </table>
                </div>`
          }
        </div>
      `;

      const form = container.querySelector("#dose-schedule-form");
      if (form) {
        form.addEventListener("submit", async (e) => {
          e.preventDefault();
          const errEl = container.querySelector("#dose-form-error");
          errEl.classList.add("hidden");

          const medId = Number(container.querySelector("#dose-med-select").value);
          const dateVal = container.querySelector("#dose-date").value.trim();
          const timeVal = container.querySelector("#dose-time").value.trim();

          if (!medId || medId <= 0) {
            errEl.textContent = "Please select a medicine.";
            errEl.classList.remove("hidden");
            return;
          }
          if (!/^\d{4}-\d{2}-\d{2}$/.test(dateVal) || !/^\d{2}:\d{2}$/.test(timeVal)) {
            errEl.textContent = "Please provide a valid date and time (YYYY-MM-DD HH:MM).";
            errEl.classList.remove("hidden");
            return;
          }

          const submitBtn = container.querySelector("#dose-submit-btn");
          submitBtn.disabled = true;
          submitBtn.textContent = "Scheduling...";
          try {
            await MedMateAPI.createDose({
              medicine_id: medId,
              scheduled_date_time: `${dateVal} ${timeVal}`,
            });
            MedMateApp.toast("Dose scheduled successfully.", "success");
            await renderScheduler(container);
          } catch (err) {
            errEl.textContent = err.message;
            errEl.classList.remove("hidden");
          } finally {
            submitBtn.disabled = false;
            submitBtn.textContent = "Schedule Dose";
          }
        });
      }

      container.querySelectorAll("[data-take-id]").forEach((btn) => {
        btn.addEventListener("click", () => handleMarkTaken(Number(btn.dataset.takeId), btn));
      });
    } catch (err) {
      container.innerHTML = MedMateApp.errorHtml(err.message);
    }
  }

  async function renderMissedAndReminders(container) {
    container.innerHTML = MedMateApp.loadingHtml("Checking missed doses and reminders...");

    try {
      const [missedRes, remindersRes] = await Promise.all([
        MedMateAPI.getMissedDoses(),
        MedMateAPI.getReminders(),
      ]);

      const missed = missedRes.doses || [];
      const reminders = remindersRes.reminders || [];
      const advisoryText = missedRes.safety_advisory || MedMateAPI.SAFETY_ADVISORY;

      container.innerHTML = `
        <div class="advisory-box" role="alert">
          <svg viewBox="0 0 24 24" width="22" height="22" fill="none" stroke="#DC2626" stroke-width="2" stroke-linecap="round" style="flex-shrink:0;margin-top:2px;"><path d="m21.73 18-8-14a2 2 0 0 0-3.48 0l-8 14A2 2 0 0 0 4 21h16a2 2 0 0 0 1.73-3Z"/><path d="M12 9v4M12 17h.01"/></svg>
          <div>
            <h2 class="advisory-title">Missed Dose Safety Advisory</h2>
            <p class="advisory-text">${escapeHtml(advisoryText)}</p>
          </div>
        </div>

        <div class="grid-2">
          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Missed Doses</h2>
                <p class="card-subtitle">Overdue beyond ${escapeHtml(missedRes.grace_period_minutes)} minute grace period</p>
              </div>
              <span class="badge badge-missed">${escapeHtml(missed.length)} missed</span>
            </div>
            ${
              missed.length === 0
                ? `<div class="state-box"><p>No missed doses recorded.</p></div>`
                : `<div class="simple-list">
                    ${missed
                      .map(
                        (d) => `
                      <div class="simple-list-item">
                        <div class="simple-list-main">
                          <div class="cell-primary">${escapeHtml(d.medicine_name || `Medicine #${d.medicine_id}`)}</div>
                          <div class="cell-muted">Scheduled: ${escapeHtml(d.scheduled_date_time)} &middot; Dose #${escapeHtml(d.dose_id)}</div>
                        </div>
                        <span class="badge badge-missed">Missed</span>
                      </div>`
                      )
                      .join("")}
                  </div>`
            }
          </div>

          <div class="card">
            <div class="card-header">
              <div>
                <h2 class="card-title">Pending Reminders</h2>
                <p class="card-subtitle">Upcoming medication reminders in scheduled order.</p>
              </div>
              <span class="badge badge-info">${escapeHtml(reminders.length)} upcoming</span>
            </div>
            ${
              reminders.length === 0
                ? `<div class="state-box"><p>No pending reminders at the moment.</p></div>`
                : `<div class="simple-list">
                    ${reminders
                      .map(
                        (r, idx) => `
                      <div class="simple-list-item">
                        <div class="simple-list-main">
                          <div class="cell-primary">${escapeHtml(r.reminder_message)}</div>
                          <div class="cell-muted">Reminder #${idx + 1} &middot; Scheduled: ${escapeHtml(r.scheduled_time)} &middot; Dose #${escapeHtml(r.dose_id)}</div>
                        </div>
                        <span class="badge badge-pending">Upcoming</span>
                      </div>`
                      )
                      .join("")}
                  </div>`
            }
          </div>
        </div>
      `;
    } catch (err) {
      container.innerHTML = MedMateApp.errorHtml(err.message);
    }
  }

  return { renderScheduler, renderMissedAndReminders };
})();
