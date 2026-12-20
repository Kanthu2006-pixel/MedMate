/* MedMate Authentication Views — Login & Registration */

const AuthPages = (() => {
  const { escapeHtml } = MedMateAPI;

  function isValidEmail(email) {
    return /^[^\s@]+@[^\s@]+\.[^\s@]{2,}$/.test(email);
  }

  function eyeOpenIcon() {
    return `<svg viewBox="0 0 24 24" width="17" height="17" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M1 12s4-8 11-8 11 8 11 8-4 8-11 8-11-8-11-8z"/><circle cx="12" cy="12" r="3"/></svg>`;
  }

  function eyeOffIcon() {
    return `<svg viewBox="0 0 24 24" width="17" height="17" fill="none" stroke="currentColor" stroke-width="2" stroke-linecap="round" stroke-linejoin="round"><path d="M17.94 17.94A10.07 10.07 0 0 1 12 20c-7 0-11-8-11-8a18.45 18.45 0 0 1 5.06-5.94"/><path d="M9.9 4.24A9.12 9.12 0 0 1 12 4c7 0 11 8 11 8a18.5 18.5 0 0 1-2.16 3.19"/><path d="M14.12 14.12a3 3 0 1 1-4.24-4.24"/><line x1="1" y1="1" x2="23" y2="23"/></svg>`;
  }

  function bindPasswordToggle(container, btnId, inputId) {
    const btn = container.querySelector(`#${btnId}`);
    const input = container.querySelector(`#${inputId}`);
    if (!btn || !input) return;

    btn.addEventListener("click", () => {
      const showing = input.type === "text";
      input.type = showing ? "password" : "text";
      btn.setAttribute("aria-label", showing ? "Show password" : "Hide password");
      btn.innerHTML = showing ? eyeOpenIcon() : eyeOffIcon();
    });
  }

  function authCardShell(title, subtitle, bodyHtml) {
    return `
      <div class="auth-page">
        <div class="auth-card">
          <div class="auth-brand">
            <img src="assets/icons/logo.svg" alt="MedMate Logo" class="auth-logo" />
            <div>
              <div class="auth-brand-name">MedMate</div>
              <div class="auth-brand-sub">Medication Safety &amp; Scheduling</div>
            </div>
          </div>
          <h1 class="auth-title">${escapeHtml(title)}</h1>
          <p class="auth-subtitle">${escapeHtml(subtitle)}</p>
          ${bodyHtml}
        </div>
        <p class="auth-footer-note">Keep your medicines, expiry alerts, and dose schedule organized in one private account.</p>
      </div>
    `;
  }

  function renderLogin(container, noticeMessage = "") {
    container.innerHTML = authCardShell(
      "Sign in to MedMate",
      "Access your personal medication overview and daily reminders.",
      `
        ${noticeMessage ? `<div class="alert alert-success" role="status"><span>${escapeHtml(noticeMessage)}</span></div>` : ""}
        <div id="login-error" class="alert alert-danger hidden" role="alert"></div>
        <form id="login-form" novalidate>
          <div class="form-group">
            <label for="login-email">Email Address</label>
            <input id="login-email" type="email" autocomplete="email" placeholder="you@example.com" required />
          </div>
          <div class="form-group">
            <label for="login-password">Password</label>
            <div class="password-field">
              <input id="login-password" type="password" autocomplete="current-password" placeholder="Enter your password" required />
              <button id="login-toggle-pw" class="pw-toggle" type="button" aria-label="Show password">${eyeOpenIcon()}</button>
            </div>
          </div>
          <button id="login-submit-btn" class="btn btn-primary auth-submit" type="submit">Sign In</button>
        </form>
        <p class="auth-switch">
          Don&apos;t have an account?
          <button id="go-register-btn" class="link-btn" type="button">Create an account</button>
        </p>
      `
    );

    bindPasswordToggle(container, "login-toggle-pw", "login-password");

    container.querySelector("#go-register-btn")?.addEventListener("click", () => {
      MedMateApp.showAuthPage("register");
    });

    const form = container.querySelector("#login-form");
    form?.addEventListener("submit", async (e) => {
      e.preventDefault();
      const errEl = container.querySelector("#login-error");
      errEl.classList.add("hidden");

      const email = container.querySelector("#login-email").value.trim();
      const password = container.querySelector("#login-password").value;

      if (!email || !password) {
        errEl.textContent = "Please enter both your email address and password.";
        errEl.classList.remove("hidden");
        return;
      }
      if (!isValidEmail(email)) {
        errEl.textContent = "Please enter a valid email address.";
        errEl.classList.remove("hidden");
        return;
      }

      const btn = container.querySelector("#login-submit-btn");
      btn.disabled = true;
      btn.textContent = "Signing in...";

      try {
        const res = await MedMateAPI.login({ email, password });
        MedMateAPI.setSessionToken(res.token);
        await MedMateApp.onAuthenticated(res.user);
      } catch (err) {
        errEl.textContent = err.message || "Unable to sign in. Please try again.";
        errEl.classList.remove("hidden");
      } finally {
        btn.disabled = false;
        btn.textContent = "Sign In";
      }
    });

    container.querySelector("#login-email")?.focus();
  }

  function renderRegister(container) {
    container.innerHTML = authCardShell(
      "Create your MedMate account",
      "Start managing your medicines and dose reminders privately.",
      `
        <div id="register-error" class="alert alert-danger hidden" role="alert"></div>
        <form id="register-form" novalidate>
          <div class="form-group">
            <label for="reg-name">Full Name</label>
            <input id="reg-name" type="text" maxlength="80" autocomplete="name" placeholder="e.g., Alex Morgan" required />
          </div>
          <div class="form-group">
            <label for="reg-email">Email Address</label>
            <input id="reg-email" type="email" maxlength="120" autocomplete="email" placeholder="you@example.com" required />
          </div>
          <div class="form-group">
            <label for="reg-password">Password</label>
            <div class="password-field">
              <input id="reg-password" type="password" maxlength="128" autocomplete="new-password" placeholder="At least 8 characters with a letter and number" required />
              <button id="reg-toggle-pw" class="pw-toggle" type="button" aria-label="Show password">${eyeOpenIcon()}</button>
            </div>
            <span class="field-hint">Use at least 8 characters including at least one letter and one number.</span>
          </div>
          <div class="form-group">
            <label for="reg-confirm">Confirm Password</label>
            <div class="password-field">
              <input id="reg-confirm" type="password" maxlength="128" autocomplete="new-password" placeholder="Re-enter your password" required />
              <button id="reg-toggle-confirm" class="pw-toggle" type="button" aria-label="Show password">${eyeOpenIcon()}</button>
            </div>
          </div>
          <button id="reg-submit-btn" class="btn btn-primary auth-submit" type="submit">Create Account</button>
        </form>
        <p class="auth-switch">
          Already have an account?
          <button id="go-login-btn" class="link-btn" type="button">Sign in</button>
        </p>
      `
    );

    bindPasswordToggle(container, "reg-toggle-pw", "reg-password");
    bindPasswordToggle(container, "reg-toggle-confirm", "reg-confirm");

    container.querySelector("#go-login-btn")?.addEventListener("click", () => {
      MedMateApp.showAuthPage("login");
    });

    const form = container.querySelector("#register-form");
    form?.addEventListener("submit", async (e) => {
      e.preventDefault();
      const errEl = container.querySelector("#register-error");
      errEl.classList.add("hidden");

      const full_name = container.querySelector("#reg-name").value.trim();
      const email = container.querySelector("#reg-email").value.trim();
      const password = container.querySelector("#reg-password").value;
      const confirm_password = container.querySelector("#reg-confirm").value;

      if (!full_name || !email || !password || !confirm_password) {
        errEl.textContent = "All fields are required.";
        errEl.classList.remove("hidden");
        return;
      }
      if (full_name.length < 2) {
        errEl.textContent = "Full name must be at least 2 characters.";
        errEl.classList.remove("hidden");
        return;
      }
      if (!isValidEmail(email)) {
        errEl.textContent = "Please enter a valid email address.";
        errEl.classList.remove("hidden");
        return;
      }
      if (password.length < 8 || !/[A-Za-z]/.test(password) || !/\d/.test(password)) {
        errEl.textContent = "Password must be at least 8 characters and include both a letter and a number.";
        errEl.classList.remove("hidden");
        return;
      }
      if (password !== confirm_password) {
        errEl.textContent = "Passwords do not match.";
        errEl.classList.remove("hidden");
        return;
      }

      const btn = container.querySelector("#reg-submit-btn");
      btn.disabled = true;
      btn.textContent = "Creating account...";

      try {
        await MedMateAPI.register({ full_name, email, password, confirm_password });
        MedMateApp.showAuthPage(
          "login",
          "Account created successfully. Please sign in with your email and password."
        );
      } catch (err) {
        errEl.textContent = err.message || "Unable to create account. Please try again.";
        errEl.classList.remove("hidden");
      } finally {
        btn.disabled = false;
        btn.textContent = "Create Account";
      }
    });

    container.querySelector("#reg-name")?.focus();
  }

  return { renderLogin, renderRegister };
})();
