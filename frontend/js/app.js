/* MedMate Application Shell — Auth Guard, Navigation, Modals, Toasts, Offline Status */

const MedMateApp = (() => {
  const PAGES = {
    dashboard: {
      title: "Dashboard",
      subtitle: "Your medication overview and daily health reminders.",
      render: (el) => DashboardPage.render(el),
    },
    medicines: {
      title: "Medicine Inventory",
      subtitle: "Manage your medicines, dosages and expiry dates.",
      render: (el) => MedicinesPage.render(el),
    },
    expiry: {
      title: "Expiry Alerts",
      subtitle: "Keep track of medicines approaching their expiry dates.",
      render: (el) => ExpiryPage.render(el),
    },
    doses: {
      title: "Dose Scheduler",
      subtitle: "Organize your medication schedule and track completed doses.",
      render: (el) => DosesPage.renderScheduler(el),
    },
    missed: {
      title: "Missed Doses",
      subtitle: "Review missed doses and stay informed about your medication schedule.",
      render: (el) => DosesPage.renderMissedAndReminders(el),
    },
    history: {
      title: "Dose History",
      subtitle: "View your previous medication activity.",
      render: (el) => HistoryPage.render(el),
    },
    settings: {
      title: "Settings",
      subtitle: "Manage your application preferences and check system availability.",
      render: (el) => SettingsPage.render(el),
    },
  };

  let currentPage = "dashboard";
  let currentUser = null;
  let sidebarOpen = false;
  let lastIsMobile = null;

  function isMobileViewport() {
    return window.matchMedia("(max-width: 820px)").matches;
  }

  function setSidebarOpen(open) {
    sidebarOpen = Boolean(open);
    const appShell = document.getElementById("app-shell");
    const overlay = document.getElementById("sidebar-overlay");
    const menuToggle = document.getElementById("menu-toggle");

    appShell?.classList.toggle("sidebar-open", sidebarOpen);
    overlay?.setAttribute("aria-hidden", String(!sidebarOpen));
    menuToggle?.setAttribute("aria-expanded", String(sidebarOpen));

    const lockScroll = sidebarOpen && isMobileViewport();
    document.body.classList.toggle("no-scroll", lockScroll);
  }

  function syncSidebarForViewport(force = false) {
    const mobile = isMobileViewport();
    if (force || lastIsMobile === null || mobile !== lastIsMobile) {
      lastIsMobile = mobile;
      setSidebarOpen(!mobile); /* Open by default on desktop, closed on mobile */
    }
  }

  function loadingHtml(text = "Loading...") {
    return `
      <div class="card">
        <div class="state-box">
          <div class="spinner"></div>
          <p>${MedMateAPI.escapeHtml(text)}</p>
        </div>
      </div>
    `;
  }

  function errorHtml(message) {
    return `
      <div class="card">
        <div class="state-box">
          <div class="alert alert-danger" style="justify-content:center;max-width:520px;margin:0 auto 14px;">
            <span>${MedMateAPI.escapeHtml(message)}</span>
          </div>
          <button class="btn btn-primary btn-sm" type="button" onclick="MedMateApp.refreshCurrentPage()">Try Again</button>
        </div>
      </div>
    `;
  }

  function setBackendStatus(isOnline) {
    const dot = document.getElementById("sidebar-status-dot");
    const text = document.getElementById("sidebar-status-text");
    const banner = document.getElementById("offline-banner");

    if (dot && text) {
      dot.classList.remove("status-checking", "status-online", "status-offline");
      if (isOnline) {
        dot.classList.add("status-online");
        text.textContent = "System connected";
      } else {
        dot.classList.add("status-offline");
        text.textContent = "Service offline";
      }
    }

    if (banner) {
      banner.classList.toggle("hidden", isOnline);
    }
  }

  function setHeaderDate(dateStr) {
    const el = document.getElementById("header-date");
    if (el && dateStr) {
      el.textContent = `Today: ${dateStr}`;
    }
  }

  function toast(message, type = "info") {
    const container = document.getElementById("toast-container");
    if (!container) return;

    const item = document.createElement("div");
    item.className = `toast toast-${type}`;
    item.textContent = message;
    container.appendChild(item);

    setTimeout(() => {
      item.remove();
    }, 3600);
  }

  function openModal(id) {
    const el = document.getElementById(id);
    if (el) el.classList.remove("hidden");
  }

  function closeModal(id) {
    const el = document.getElementById(id);
    if (el) el.classList.add("hidden");
    if (id === "medicine-modal" && typeof MedMateScanner !== "undefined") {
      MedMateScanner.reset();
    }
  }

  function closeMobileSidebar() {
    if (isMobileViewport()) {
      setSidebarOpen(false);
    }
  }

  function updateUserDisplay(user) {
    const nameEl = document.getElementById("sidebar-user-name");
    const emailEl = document.getElementById("sidebar-user-email");
    const avatarEl = document.getElementById("sidebar-user-avatar");

    const fullName = (user && user.full_name) ? user.full_name : "User";
    if (nameEl) nameEl.textContent = fullName;
    if (emailEl) emailEl.textContent = (user && user.email) ? user.email : "";
    if (avatarEl) avatarEl.textContent = fullName.trim().charAt(0).toUpperCase() || "U";
  }

  function showAuthPage(pageKey = "login", noticeMessage = "") {
    currentUser = null;
    setSidebarOpen(false);
    document.getElementById("app-shell")?.classList.add("hidden");
    const authShell = document.getElementById("auth-shell");
    if (authShell) {
      authShell.classList.remove("hidden");
      if (pageKey === "register") {
        AuthPages.renderRegister(authShell);
      } else {
        AuthPages.renderLogin(authShell, noticeMessage);
      }
    }

    const targetHash = pageKey === "register" ? "#register" : "#login";
    if (window.location.hash !== targetHash) {
      history.replaceState(null, "", targetHash);
    }
  }

  async function onAuthenticated(user, targetPage = "dashboard") {
    currentUser = user;
    updateUserDisplay(user);

    document.getElementById("auth-shell")?.classList.add("hidden");
    document.getElementById("app-shell")?.classList.remove("hidden");
    syncSidebarForViewport(true);

    const nextPage = PAGES[targetPage] ? targetPage : "dashboard";
    await navigate(nextPage);
  }

  function handleUnauthorized() {
    MedMateAPI.clearSessionToken();
    if (currentUser !== null) {
      toast("Your session has expired. Please sign in again.", "warning");
    }
    showAuthPage("login");
  }

  async function handleLogout() {
    try {
      await MedMateAPI.logout();
    } catch (_err) {
      /* Even if offline, clear client session and return to login. */
    }
    MedMateAPI.clearSessionToken();
    toast("You have been logged out.", "info");
    showAuthPage("login");
  }

  function getCurrentUser() {
    return currentUser;
  }

  async function navigate(pageKey) {
    if (!currentUser || !MedMateAPI.getSessionToken()) {
      showAuthPage(pageKey === "register" ? "register" : "login");
      return;
    }

    const page = PAGES[pageKey] || PAGES.dashboard;
    currentPage = PAGES[pageKey] ? pageKey : "dashboard";

    document.querySelectorAll(".nav-item").forEach((btn) => {
      btn.classList.toggle("active", btn.dataset.page === currentPage);
    });

    document.querySelectorAll(".page-view").forEach((sec) => {
      sec.classList.toggle("active", sec.id === `page-${currentPage}`);
    });

    document.getElementById("page-title").textContent = page.title;
    document.getElementById("page-subtitle").textContent = page.subtitle;

    closeMobileSidebar();

    if (window.location.hash !== `#${currentPage}`) {
      history.replaceState(null, "", `#${currentPage}`);
    }

    const viewEl = document.getElementById(`page-${currentPage}`);
    if (viewEl) {
      await page.render(viewEl);
    }
  }

  async function refreshCurrentPage() {
    if (!currentUser) return;
    const page = PAGES[currentPage];
    const viewEl = document.getElementById(`page-${currentPage}`);
    if (page && viewEl) {
      await page.render(viewEl);
    }
  }

  async function init() {
    document.querySelectorAll(".nav-item").forEach((btn) => {
      btn.addEventListener("click", () => navigate(btn.dataset.page));
    });

    const menuToggle = document.getElementById("menu-toggle");
    const overlay = document.getElementById("sidebar-overlay");
    const closeBtn = document.getElementById("sidebar-close");

    menuToggle?.addEventListener("click", () => setSidebarOpen(true));
    closeBtn?.addEventListener("click", () => setSidebarOpen(false));
    overlay?.addEventListener("click", () => setSidebarOpen(false));

    window.addEventListener("resize", () => {
      if (currentUser) {
        syncSidebarForViewport(false);
      }
    });

    document.getElementById("global-refresh")?.addEventListener("click", () => {
      refreshCurrentPage();
    });

    document.getElementById("logout-btn")?.addEventListener("click", handleLogout);

    document.querySelectorAll("[data-close-modal]").forEach((el) => {
      el.addEventListener("click", () => closeModal(el.dataset.closeModal));
    });

    document.addEventListener("keydown", (e) => {
      if (e.key === "Escape") {
        const openModals = document.querySelectorAll(".modal:not(.hidden)");
        if (openModals.length > 0) {
          openModals.forEach((m) => closeModal(m.id));
        } else if (sidebarOpen && isMobileViewport()) {
          setSidebarOpen(false);
        }
      }
    });

    const now = new Date();
    const fallbackDate = `${now.getFullYear()}-${String(now.getMonth() + 1).padStart(2, "0")}-${String(now.getDate()).padStart(2, "0")}`;
    setHeaderDate(fallbackDate);

    const initialHash = window.location.hash.replace("#", "").trim();
    const existingToken = MedMateAPI.getSessionToken();

    if (!existingToken) {
      showAuthPage(initialHash === "register" ? "register" : "login");
      return;
    }

    try {
      const me = await MedMateAPI.getMe();
      const targetPage = PAGES[initialHash] ? initialHash : "dashboard";
      await onAuthenticated(me.user, targetPage);
    } catch (_err) {
      MedMateAPI.clearSessionToken();
      showAuthPage(initialHash === "register" ? "register" : "login");
    }
  }

  document.addEventListener("DOMContentLoaded", init);

  const api = {
    navigate,
    refreshCurrentPage,
    setBackendStatus,
    setHeaderDate,
    showAuthPage,
    onAuthenticated,
    handleUnauthorized,
    getCurrentUser,
    toast,
    openModal,
    closeModal,
    loadingHtml,
    errorHtml,
  };

  window.MedMateApp = api;
  return api;
})();
