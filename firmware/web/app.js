!(function () {
  "use strict";
  const l10n = window.KukushkaLocale;
  var e = "/api/v1",
    t = [
      "overview",
      "clock",
      "content",
      "feeds",
      "alarms",
      "telegram",
      "network",
      "system",
      "setup",
    ],
    a = { overview: !0, clock: !0 },
    s = { overview: !0, content: !0, feeds: !0 },
    n = {
      0: l10n.text("Clear sky"),
      1: "Mainly clear",
      2: l10n.text("Partly cloudy"),
      3: l10n.text("Overcast"),
      45: "Fog",
      48: "Rime fog",
      51: "Light drizzle",
      53: "Drizzle",
      55: "Dense drizzle",
      56: "Freezing drizzle",
      57: "Freezing drizzle",
      61: "Light rain",
      63: "Rain",
      65: "Heavy rain",
      66: "Freezing rain",
      67: "Freezing rain",
      71: "Light snow",
      73: "Snow",
      75: "Heavy snow",
      77: "Snow grains",
      80: "Rain showers",
      81: "Rain showers",
      82: "Violent showers",
      85: "Snow showers",
      86: "Heavy snow showers",
      95: "Thunderstorm",
      96: "Thunderstorm with hail",
      99: "Severe thunderstorm",
    },
    i = ["SU", "MO", "TU", "WE", "TH", "FR", "SA"],
    r = [
      l10n.text("Sunday"),
      l10n.text("Monday"),
      l10n.text("Tuesday"),
      l10n.text("Wednesday"),
      l10n.text("Thursday"),
      l10n.text("Friday"),
      l10n.text("Saturday"),
    ],
    o = [
      { code: "en", name: "English" },
      { code: "ru", name: "Русский" },
      { code: "de", name: "Deutsch" },
      { code: "zh-Hans", name: "简体中文" },
      { code: "es", name: "Español" },
      { code: "fil", name: "Filipino" },
    ],
    c = {
      crimson: {
        label: "Coral",
        accent: "#FF6B5B",
        bg: "#000000",
        digits: "#FF6B5B",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(255,107,91,.12)",
        line: "rgba(255,107,91,.38)",
      },
      amber: {
        label: "Amber",
        accent: "#FFB340",
        bg: "#000000",
        digits: "#FFB340",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(255,179,64,.12)",
        line: "rgba(255,179,64,.38)",
      },
      matrix: {
        label: "Mint",
        accent: "#5EE6A0",
        bg: "#000000",
        digits: "#5EE6A0",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(94,230,160,.12)",
        line: "rgba(94,230,160,.38)",
      },
      ice: {
        label: "Ice",
        accent: "#7CC8FF",
        bg: "#000000",
        digits: "#7CC8FF",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(124,200,255,.12)",
        line: "rgba(124,200,255,.38)",
      },
      "red-led": {
        label: "Red",
        accent: "#FF3B30",
        bg: "#000000",
        digits: "#FF3B30",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(255,59,48,.12)",
        line: "rgba(255,59,48,.38)",
      },
      mono: {
        label: "Mono",
        accent: "#BDBDBD",
        bg: "#000000",
        digits: "#F5F5F5",
        muted: "#8E8E93",
        rule: "#2A2A2A",
        soft: "rgba(189,189,189,.12)",
        line: "rgba(189,189,189,.38)",
      },
    },
    l =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><rect x="5" y="10" width="14" height="10" rx="2"/><path d="M8 10V7a4 4 0 0 1 8 0v3"/></svg>',
    d =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><path d="M6 9.5a6 6 0 0 1 12 0c0 5 2 6 2 6H4s2-1 2-6Z" stroke-linejoin="round"/><path d="M10 19a2 2 0 0 0 4 0" stroke-linecap="round"/></svg>',
    u =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><path d="m4 20 4.5-1 9-9a2.1 2.1 0 0 0-3-3l-9 9L4 20Z" stroke-linejoin="round"/><path d="m13.5 6.5 3 3" stroke-linecap="round"/></svg>',
    p =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><path d="M4 7h16M9 7V5h6v2M7 7l1 12h8l1-12" stroke-linejoin="round" stroke-linecap="round"/><path d="M10 11v5M14 11v5" stroke-linecap="round"/></svg>',
    v =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2" aria-hidden="true"><path d="m5 12.5 4.5 4.5L19 7" stroke-linecap="round" stroke-linejoin="round"/></svg>',
    m =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><circle cx="12" cy="12" r="9"/><path d="M12 11v5M12 8h.01" stroke-linecap="round"/></svg>',
    f =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><path d="M12 3 2.8 20h18.4L12 3Z" stroke-linejoin="round"/><path d="M12 9v4M12 17h.01" stroke-linecap="round"/></svg>',
    h =
      '<svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" aria-hidden="true"><path d="M3.5 8.8a13 13 0 0 1 17 0M6.7 12.3a8.5 8.5 0 0 1 10.6 0M10 15.8a3.8 3.8 0 0 1 4 0" stroke-linecap="round"/><circle cx="12" cy="19.2" r="1.2" fill="currentColor" stroke="none"/></svg>',
    b =
      l10n.markup('<div class="loading"><span class="spinner" aria-hidden="true"></span>Loading Kukushka…</div>'),
    w = {
      route: "overview",
      booted: !1,
      status: null,
      config: null,
      setup: null,
      version: null,
      languages: null,
      timezones: null,
      alarms: [],
      alarmsLoaded: !1,
      alarmsLoading: !1,
      alarmsError: null,
      scan: (function () {
        try {
          var e = JSON.parse(localStorage.getItem("kukushka.scan.v1") || "[]");
          return Array.isArray(e)
            ? e.filter(function (e) {
                return e && "string" == typeof e.ssid;
              })
            : [];
        } catch (e) {
          return [];
        }
      })(),
      scanBusy: !1,
      scanSelected: null,
      netError: null,
      netPw: "",
      netPwVisible: !1,
      wiz: null,
      clock: {
        draft: null,
        dirty: !1,
        saving: !1,
        brightnessTimer: 0,
        brightnessBusy: !1,
      },
      screen: { timer: 0, token: 0, busy: !1, frame: null },
      content: {
        data: null,
        config: null,
        draft: null,
        dirty: !1,
        saving: !1,
        pollTimer: 0,
        pollBusy: !1,
        lastFetch: 0,
      },
      statusTimer: 0,
      statusBusy: !1,
      offline: !1,
    };
  function g(e, t) {
    return (t || document).querySelector(e);
  }
  function y(e, t) {
    return Array.prototype.slice.call((t || document).querySelectorAll(e));
  }
  function k(e) {
    return String(null == e ? "" : e).replace(/[&<>"']/g, function (e) {
      return {
        "&": "&amp;",
        "<": "&lt;",
        ">": "&gt;",
        '"': "&quot;",
        "'": "&#39;",
      }[e];
    });
  }
  function x(e) {
    return String(e).padStart(2, "0");
  }
  function T(e, t, a) {
    return Math.min(a, Math.max(t, e));
  }
  function S(e) {
    if (null == e || isNaN(e)) return "—";
    e = Math.max(0, Math.floor(e));
    var t = Math.floor(e / 86400),
      a = Math.floor((e % 86400) / 3600),
      s = Math.floor((e % 3600) / 60),
      n = e % 60;
    return t
      ? t + "d " + a + "h " + x(s) + "m"
      : a
        ? a + "h " + x(s) + "m"
        : s
          ? s + "m " + x(n) + "s"
          : n + "s";
  }
  function z(e) {
    return null == e || isNaN(e)
      ? "—"
      : e < 1048576
        ? (e / 1024).toFixed(1) + " KB"
        : (e / 1024 / 1024).toFixed(1) + " MB";
  }
  function N(e) {
    return null == e ? "—" : e + " dBm";
  }
  function A(e) {
    for (
      var t = null == e ? 0 : e >= -55 ? 4 : e >= -67 ? 3 : e >= -78 ? 2 : 1,
        a =
          '<span class="rssi" role="img" aria-label="Signal ' +
          t +
          ' of 4" title="' +
          k(N(e)) +
          '">',
        s = 1;
      s <= 4;
      s++
    )
      a += '<i class="' + (s <= t ? "on" : "") + '"></i>';
    return a + "</span>";
  }
  function C(e) {
    return (
      {
        ap: l10n.text("AP mode"),
        connecting: l10n.text("Connecting"),
        connected: l10n.text("Connected"),
        offline: l10n.text("Offline"),
      }[e] || "Unknown"
    );
  }
  function L(e) {
    return "connected" === e
      ? "on"
      : "ap" === e || "connecting" === e
        ? "ap"
        : "";
  }
  function _(e) {
    return null == e || isNaN(e)
      ? ""
      : (e = Math.max(0, Math.floor(e))) < 60
        ? "in " + e + " s"
        : e < 3600
          ? "in " + Math.floor(e / 60) + " min"
          : "in " +
            Math.floor(e / 3600) +
            " h " +
            x(Math.floor((e % 3600) / 60)) +
            " min";
  }
  function E(e) {
    if (!e) return "—";
    var t = String(e).split("-").map(Number);
    if (t.length < 3 || !t[0] || !t[1] || !t[2]) return String(e);
    try {
      return new Intl.DateTimeFormat("en-GB", {
        weekday: "long",
        day: "numeric",
        month: "long",
        year: "numeric",
        timeZone: "UTC",
      }).format(new Date(Date.UTC(t[0], t[1] - 1, t[2], 12)));
    } catch (t) {
      return String(e);
    }
  }
  function P(e) {
    var t = ((w.languages && w.languages.items) || o).find(function (t) {
      return t.code === e;
    });
    return t ? t.name : e || "—";
  }
  function F(e) {
    return c[e] || c.crimson;
  }
  function M() {
    var e = w.status || {};
    return {
      s: e,
      wifi: e.wifi || {},
      time: e.time || {},
      alarms: e.alarms || {},
      setup: e.setup || {},
    };
  }
  function R() {
    var e = w.setup || {},
      t = (w.status && w.status.wifi) || {},
      a = e.ap_ip || t.ap_ip || "192.168.4.1";
    return {
      ssid: e.ap_ssid || t.ap_ssid || "Kukushka-XXXX",
      password: e.ap_password || t.ap_password || "—",
      ip: a,
      url: e.url || "http://" + a + "/setup",
    };
  }
  function D(e, t) {
    var a = Array.isArray(e)
      ? Array.from(
          new Set(
            e.map(Number).filter(function (e) {
              return e >= 0 && e <= 6;
            }),
          ),
        ).sort()
      : [];
    if (t || !a.length) return l10n.text("Once");
    if (7 === a.length) return l10n.text("Every day");
    var s = a.join(",");
    return "1,2,3,4,5" === s
      ? "Mon–Fri"
      : "0,6" === s
        ? l10n.text("Weekend")
        : a
            .map(function (e) {
              return i[e];
            })
            .join(" ");
  }
  function O(e) {
    try {
      return new Intl.DateTimeFormat("en-GB", {
        timeZone: e,
        hour: "2-digit",
        minute: "2-digit",
        hour12: !1,
      }).format(new Date());
    } catch (e) {
      return "--:--";
    }
  }
  function H() {
    try {
      localStorage.setItem(
        "kukushka.scan.v1",
        JSON.stringify(w.scan.slice(0, 24)),
      );
    } catch (e) {}
  }
  function B(e) {
    var t = F(e),
      a = document.documentElement;
    (a.style.setProperty("--accent", t.accent),
      a.style.setProperty("--accent-soft", t.soft),
      a.style.setProperty("--accent-line", t.line),
      a.setAttribute("data-theme", e || "crimson"));
  }
  function U(e, t, a) {
    var s = g("#toast-stack");
    if (s) {
      var n = document.createElement("div");
      ((n.className = "toast " + (t || "")),
        n.setAttribute("role", "error" === t ? "alert" : "status"),
        (n.innerHTML =
          '<span class="toast-mark" aria-hidden="true"></span><span class="toast-msg">' +
          k(e) +
          l10n.markup('</span><button type="button" class="toast-close" aria-label="Dismiss notification">&times;</button>')),
        s.appendChild(n));
      var i = setTimeout(r, a || 4600);
      n.querySelector(".toast-close").addEventListener("click", r);
    }
    function r() {
      (clearTimeout(i), n.parentNode && n.parentNode.removeChild(n));
    }
  }
  function W() {
    w.offline = !0;
    var e = g("#offline-banner");
    e && (e.hidden = !1);
  }
  function j() {
    w.offline = !1;
    var e = g("#offline-banner");
    e && (e.hidden = !0);
  }
  /* --- admin auth gate ---------------------------------------------------
   * The local API only speaks HTTP Basic auth. The password the user types is
   * kept in sessionStorage (this tab only, gone when the tab closes) and sent
   * as "Authorization: Basic base64(admin:<password>)". Any 401 opens one
   * shared password dialog; requests wait for it and are retried once. */
  var AUTH_KEY = "kukushka.auth.v1",
    authPrompt = null;

  function authPassword() {
    try {
      return sessionStorage.getItem(AUTH_KEY) || "";
    } catch (e) {
      return "";
    }
  }
  function authSet(e) {
    try {
      e
        ? sessionStorage.setItem(AUTH_KEY, e)
        : sessionStorage.removeItem(AUTH_KEY);
    } catch (e) {}
  }
  function authB64(e) {
    try {
      return btoa(e);
    } catch (t) {
      return btoa(unescape(encodeURIComponent(e)));
    }
  }
  function authHeaders(e) {
    var t = void 0 === e ? authPassword() : e;
    return t ? { Authorization: "Basic " + authB64("admin:" + t) } : {};
  }
  function authFetch(t, a) {
    (a = a || {}).headers = Object.assign({}, a.headers || {}, authHeaders());
    return fetch(t, a);
  }
  function authGate() {
    if (authPassword()) return Promise.resolve(!0);
    return (
      authPrompt ||
      (authPrompt = new Promise(function (e) {
        authDialog(e);
      }))
    );
  }
  async function authRequest(t, a) {
    var s = await authFetch(t, a);
    if (401 === s.status) {
      authSet("");
      if (await authGate()) {
        /* The caller's 9 s timeout may have expired while the dialog was open;
         * retry without its abort signal so a slow typist is not punished. */
        var r = Object.assign({}, a || {});
        delete r.signal;
        s = await authFetch(t, r);
      }
    }
    return s;
  }
  function authButton() {
    var e = g("#auth-btn");
    if (e) {
      var t = !!authPassword();
      ((e.textContent = t ? l10n.text("Sign out") : l10n.text("Sign in")),
        e.setAttribute(
          "aria-label",
          t ? l10n.text("Sign out of the web interface") : l10n.text("Sign in to the web interface"),
        ),
        (e.title = t
          ? "Sign out — the password is kept only for this browser tab"
          : l10n.text("Enter the admin password shown on the clock screen")));
    }
  }
  function authSignOut() {
    (authSet(""), authButton(), location.reload());
  }
  function authAction() {
    authPassword() ? authSignOut() : authGate().then(authButton);
  }
  function authDialog(done) {
    var e = g("#modal-root");
    if (!e) return done(!1);
    e.innerHTML = `
      <div class="modal-backdrop" id="auth-backdrop">
        <div class="modal auth-modal" role="dialog" aria-modal="true" aria-labelledby="auth-title">
          <form id="auth-form">
            <h2 id="auth-title">${l10n.text("Sign in")}</h2>
            <label for="auth-pass">${l10n.text("Password")}</label>
            <div class="auth-password-row">
              <input id="auth-pass" name="password" type="text" autocomplete="current-password"
                     autocapitalize="off" autocorrect="off" spellcheck="false" maxlength="16" required
                     aria-describedby="auth-hint">
              <button id="auth-visibility" type="button">${l10n.text("Hide")}</button>
            </div>
            <p id="auth-hint">${l10n.text("Find the admin password on the clock’s Setup screens. From the time screen, hold the side button to open Setup.")}</p>
            <p class="auth-error" id="auth-error" role="alert" hidden></p>
            <button id="auth-submit" type="submit">${l10n.text("Sign in")}</button>
          </form>
        </div>
      </div>`;
    document.body.classList.add("modal-open");
    var t = g("#auth-form", e),
      a = g("#auth-pass", e),
      s = g("#auth-error", e),
      n = g("#auth-submit", e),
      visibility = g("#auth-visibility", e);
    visibility.addEventListener("click", function () {
      const hide = a.type === "text";
      a.type = hide ? "password" : "text";
      visibility.textContent = hide ? l10n.text("Show") : l10n.text("Hide");
    });
    a.focus();
    t.addEventListener("submit", async function (e) {
      e.preventDefault();
      var i = a.value;
      if (!i) return (a.focus(), void 0);
      ((n.disabled = !0), (n.textContent = "Checking…"), (s.hidden = !0));
      try {
        var r = await fetch("/api/v1/status", {
          headers: authHeaders(i),
          cache: "no-store",
        });
        if (401 === r.status || 403 === r.status)
          throw { auth: "wrong" };
        if (!r.ok) throw { auth: "http" };
        (authSet(i),
          (authPrompt = null),
          authButton(),
          U(l10n.text("Signed in to the clock"), "success", 2600),
          we(),
          done(!0));
      } catch (e) {
        ((s.textContent =
          "wrong" === (e && e.auth)
            ? l10n.text("Wrong password. Try again.")
            : l10n.text("The clock did not answer. Check the connection and try again.")),
          (s.hidden = !1),
          (n.disabled = !1),
          (n.textContent = l10n.text("Sign in")),
          a.select());
      }
    });
  }
  function authChangePassword() {
    if (!authPassword()) return void authGate();
    var e = g("#modal-root");
    if (e) {
      e.innerHTML =
        l10n.markup('<div class="modal-backdrop" id="pw-backdrop"><div class="modal" role="dialog" aria-modal="true" aria-labelledby="pw-title"><form id="pw-form"><div class="modal-head"><h2 id="pw-title">Change admin password</h2><button type="button" class="modal-close" aria-label="Close dialog">&times;</button></div><div class="modal-body"><p class="modal-desc">The new password must be 8–16 printable characters. Other browsers and phones keep using the old password until you sign in again there.</p><div class="field"><label class="field-label" for="pw-current">Current password</label><input class="input" id="pw-current" type="password" autocomplete="current-password" required></div><div class="field"><label class="field-label" for="pw-new">New password</label><input class="input" id="pw-new" type="password" autocomplete="new-password" minlength="8" maxlength="16" required></div><div class="field"><label class="field-label" for="pw-repeat">Repeat new password</label><input class="input" id="pw-repeat" type="password" autocomplete="new-password" minlength="8" maxlength="16" required></div><div class="auth-error" id="pw-error" role="alert" hidden></div></div><div class="modal-foot"><div></div><div class="right"><button type="button" class="btn ghost" data-pw-cancel="1">Cancel</button><button class="btn primary" type="submit" id="pw-submit">Save password</button></div></div></form></div></div>');
      document.body.classList.add("modal-open");
      var t = g("#pw-backdrop", e),
        a = g("#pw-form", e),
        s = g("#pw-current", e),
        n = g("#pw-new", e),
        i = g("#pw-repeat", e),
        r = g("#pw-error", e),
        o = g("#pw-submit", e),
        c = function () {
          ((r.hidden = !0), (o.disabled = !1), (o.textContent = l10n.text("Save password")));
        };
      (g(".modal-close", t).addEventListener("click", we),
        g("[data-pw-cancel]", t).addEventListener("click", we),
        t.addEventListener("click", function (e) {
          e.target === t && we();
        }),
        s.focus(),
        a.addEventListener("submit", async function (e) {
          var t;
          if ((e.preventDefault(), !s.value))
            return ((r.textContent = "Enter the current password."), void (r.hidden = !1));
          if (n.value.length < 8 || n.value.length > 16)
            return (
              (r.textContent = l10n.text("The new password must be 8–16 characters.")),
              void (r.hidden = !1)
            );
          if (n.value !== i.value)
            return (
              (r.textContent = l10n.text("The new passwords do not match.")),
              void (r.hidden = !1)
            );
          ((o.disabled = !0), (o.textContent = l10n.text("Saving…")), (r.hidden = !0));
          try {
            (await I("/admin/password", {
              method: "POST",
              body: { current: s.value, new: n.value },
              silent: !0,
            }),
              authSet(n.value),
              authButton(),
              we(),
              U(l10n.text("Admin password changed"), "success", 3200));
          } catch (e) {
            ((t =
              "wrong_password" === (e && e.code)
                ? l10n.text("The current password is wrong.")
                : (e && e.message) || l10n.text("Could not change the password.")),
              (r.textContent = t),
              (r.hidden = !1),
              c());
          }
        }));
    }
  }
  async function I(t, a) {
    var s = (a = a || {}).method || "GET",
      n = new AbortController(),
      i = setTimeout(function () {
        n.abort();
      }, a.timeout || 9e3),
      r = { Accept: "application/json" };
    void 0 !== a.body && (r["Content-Type"] = "application/json");
    try {
      var o = await authRequest(e + t, {
        method: s,
        headers: r,
        body: void 0 !== a.body ? JSON.stringify(a.body) : void 0,
        cache: "no-store",
        credentials: "same-origin",
        signal: n.signal,
      });
      j();
      var c = null;
      if (
        -1 !== (o.headers.get("content-type") || "").indexOf("application/json")
      )
        try {
          c = await o.json();
        } catch (e) {
          c = null;
        }
      if (!o.ok) {
        var l = new Error(
          (c && (c.message || c.error)) || "Request failed (" + o.status + ")",
        );
        throw (
          (l.status = o.status),
          (l.code = c && c.error),
          (l.payload = c),
          a.silent || U(l.message, "error"),
          l
        );
      }
      /* Let LVGL draw the new palette before requesting its framebuffer. */
      if (t === "/config" && a.body && typeof a.body.theme === "string") {
        X();
        if (w.route === "clock") {
          q("stale", l10n.text("Updating…"));
          w.screen.timer = setTimeout(J, 250);
        }
      } else if (s !== "GET") {
        J();
      }
      return c;
    } catch (l) {
      throw (
        "AbortError" === l.name &&
          (l.message = "The clock took too long to respond."),
        l.status ||
          (W(), a.silent || U(l.message || l10n.text("Connection lost"), "error")),
        l
      );
    } finally {
      clearTimeout(i);
    }
  }
  async function K(e) {
    var t = await I("/status", { silent: !1 !== e });
    return (
      (function (e) {
        var t = (w.status && w.status.wifi) || {};
        if (
          ((w.status = e),
          e &&
            e.setup &&
            (w.setup = Object.assign({}, w.setup || {}, {
              needed: !!e.setup.needed,
              completed: !!e.setup.completed,
            })),
          Z(),
          "setup" === w.route && w.wiz && w.wiz.done)
        ) {
          var a = (e && e.wifi) || {};
          (t.state === a.state && t.ip === a.ip) || ce();
        }
      })(t),
      t
    );
  }
  async function waitForWifi(ssid, finishSetup) {
    var deadline = Date.now() + 60000;
    while (Date.now() < deadline) {
      await new Promise(function (resolve) { setTimeout(resolve, 1300); });
      var status;
      try {
        status = await I("/status", { silent: true, timeout: 3500 });
      } catch (err) {
        if (err.status === 401) throw err;
        // The setup AP can briefly change channel while the station joins.
        continue;
      }
      var wifi = status.wifi || {};
      if (wifi.join_pending) continue;
      if (wifi.join_error) throw new Error(wifi.join_error);
      if (wifi.state === "connected" && wifi.ssid === ssid && wifi.ip &&
          (!finishSetup || (status.setup && status.setup.completed))) {
        return wifi;
      }
    }
    throw new Error("Wi-Fi connection could not be confirmed. Check the password and try again.");
  }
  function G(e, t) {
    y('[data-live="' + e + '"]').forEach(function (e) {
      e.textContent = t;
    });
  }
  function Z() {
    var e = M(),
      t = e.s,
      a = e.wifi,
      s = e.time,
      n = e.alarms,
      i = w.config || {},
      r = R();
    (G("device-name", t.device_name || i.device_name || "Kukushka"),
      G("fw", t.fw || (w.version && w.version.fw) || "—"),
      G("build", t.build || (w.version && w.version.build) || "—"),
      G("uptime", S(t.uptime_s)),
      G("heap", z(t.heap_internal == null ? t.heap_free : t.heap_internal)),
      G("psram", z(t.psram_free)),
      G("temp", null == t.temp_c ? "—" : Number(t.temp_c).toFixed(1) + " °C"),
      G("device-hms", s.hms || "--:--:--"),
      G("device-hm", s.hhmm || "--:--"),
      G("device-date", E(s.date_iso)),
      G("timezone", s.tz || i.tz || "—"),
      G("wifi-ssid", a.ssid || l10n.text("Not connected")),
      G("wifi-ip", a.ip || "—"),
      G("wifi-rssi", N(a.rssi)),
      G("wifi-state", C(a.state)),
      G("ap-ssid", r.ssid),
      G("ap-password", r.password),
      G("ap-ip", r.ip),
      G("ap-url", r.url),
      G("ap-clients", String(null == a.ap_clients ? "—" : a.ap_clients)),
      G("lang", P(t.lang || i.lang)),
      G(
        "next-alarm",
        n.next
          ? x(n.next.hour) +
              ":" +
              x(n.next.minute) +
              (n.next.label ? " · " + n.next.label : "")
          : l10n.text("No alarms"),
      ),
      G("next-alarm-in", n.next ? _(n.next.in_s) : ""),
      y('[data-live="wifi-bars"]').forEach(function (e) {
        e.innerHTML = A(a.rssi);
      }),
      y('[data-live="wifi-state"]').forEach(function (e) {
        ((e.textContent = C(a.state)),
          e.classList.toggle("on", "connected" === a.state),
          e.classList.toggle(
            "ap",
            "ap" === a.state || "connecting" === a.state,
          ));
      }),
      (function () {
        var e = M(),
          t = e.time,
          a = e.wifi,
          s = g("#chrome-time");
        s && (s.textContent = t.hhmm || "--:--");
        var n = g("#ap-badge");
        if (n) {
          var i = "ap" === a.state || "connecting" === a.state;
          ((n.hidden = !i),
            (n.title = i
              ? "The clock is serving its own Wi-Fi access point"
              : ""));
        }
        document.title = (t.hhmm ? t.hhmm + " · " : "") + l10n.text("Kukushka 2.0");
      })(),
      V());
  }
  function V() {
    var e = g("#ringing-banner");
    if (e) {
      var t = w.status && w.status.ringing;
      if (t) {
        e.hidden = !1;
        var a = t.label || l10n.text("Alarm ") + (t.alarm_id || ""),
          s = g("#ring-label");
        s && (s.textContent = a);
        var n = g("#ring-sub");
        n &&
          (n.textContent = t.snoozed
            ? "Snoozed — the clock will ring again soon"
            : l10n.text("The alarm is ringing on the clock right now"));
      } else e.hidden = !0;
    }
  }
  function $(e) {
    var t = g("#screen-canvas");
    if (t && e && !(e.byteLength < 64800)) {
      for (
        var a = t.getContext("2d", { alpha: !1 }),
          s = new DataView(e.buffer, e.byteOffset, 64800),
          n = a.createImageData(240, 135),
          i = n.data,
          r = 0,
          o = 0;
        r < 32400;
        r++, o += 4
      ) {
        var c = s.getUint16(2 * r, !0);
        ((i[o] = (255 * ((c >> 11) & 31)) / 31),
          (i[o + 1] = (255 * ((c >> 5) & 63)) / 63),
          (i[o + 2] = (255 * (31 & c)) / 31),
          (i[o + 3] = 255));
      }
      a.putImageData(n, 0, 0);
    }
  }
  function q(e, t) {
    var a = g("#preview-state");
    a &&
      ((a.className =
        "live " + ("error" === e ? "err" : "stale" === e ? "stale" : "")),
      (a.innerHTML = '<span class="dot"></span>' + k(t)));
  }
  function X() {
    (w.screen.timer && clearTimeout(w.screen.timer),
      (w.screen.timer = 0),
      w.screen.token++);
  }
  function J() {
    if (
      (X(),
      q("stale", l10n.text("Updating…")),
      a[w.route] && !document.hidden && !w.screen.busy)
    ) {
      var t = ++w.screen.token;
      (w.screen.frame && $(w.screen.frame),
        (async function () {
          w.screen.busy = !0;
          var a = new AbortController(),
            s = setTimeout(function () {
              a.abort();
            }, 3500);
          try {
            var n = await authRequest(e + "/screen", {
              cache: "no-store",
              signal: a.signal,
              credentials: "same-origin",
            });
            if (!n.ok)
              throw new Error("Screen request failed (" + n.status + ")");
            var i = new Uint8Array(await n.arrayBuffer());
            if (i.byteLength < 64800) throw new Error("Short screen frame");
            ((w.screen.frame = i),
              t === w.screen.token && ($(i), q("live", l10n.text("Snapshot")), j()));
          } catch (e) {
            (t === w.screen.token && q("error", l10n.text("Screen unavailable")),
              e instanceof TypeError && W());
          } finally {
            (clearTimeout(s), (w.screen.busy = !1));
          }
        })());
    }
  }
  async function Y() {
    w.alarmsLoading = !0;
    try {
      var e = await I("/alarms", { silent: !0 });
      ((w.alarms = Array.isArray(e && e.alarms) ? e.alarms : []),
        (w.alarmsLoaded = !0),
        (w.alarmsError = null));
    } catch (e) {
      w.alarmsError = e.message || l10n.text("Could not load alarms");
    } finally {
      w.alarmsLoading = !1;
    }
  }
  async function Q() {
    try {
      w.version = await I("/version", { silent: !0 });
    } catch (e) {}
  }
  async function ee(e, t) {
    if ("setup" === e) {
      if (!w.languages)
        try {
          w.languages = await I("/languages", { silent: !0 });
        } catch (e) {}
      if (!w.timezones)
        try {
          w.timezones = await I("/timezones", { silent: !0 });
        } catch (e) {}
      if (!w.setup)
        try {
          w.setup = await I("/setup", { silent: !0 });
        } catch (e) {}
      if (!w.config)
        try {
          ((w.config = await I("/config", { silent: !0 })),
            B(w.config && w.config.theme));
        } catch (e) {}
      oe();
    } else if ("clock" === e) {
      if (!w.config || t)
        try {
          ((w.config = await I("/config", { silent: !0 })),
            B(w.config && w.config.theme));
        } catch (e) {}
      w.clock.draft || te();
    } else if (["content", "feeds"].includes(e)) {
      try {
        w.content.config = await I("/content/config", { silent: !0 });
      } catch (e) {}
      Ce();
      try {
        await Le(!0);
      } catch (e) {}
    } else if ("alarms" === e) await Y();
    else if ("system" === e) (w.version && !t) || (await Q());
    else if ("network" === e) {
      if (!w.setup)
        try {
          w.setup = await I("/setup", { silent: !0 });
        } catch (e) {}
      if (!w.scan.length)
        try {
          var a = await I("/wifi/networks", { silent: !0 });
          a &&
            Array.isArray(a.networks) &&
            a.networks.length &&
            ((w.scan = a.networks), H());
        } catch (e) {}
    }
    if (!w.setup && "setup" !== e)
      try {
        w.setup = await I("/setup", { silent: !0 });
      } catch (e) {}
  }
  function te() {
    var e = w.config || {};
    ((w.clock.draft = {
      clock_format: 12 === Number(e.clock_format) ? 12 : 24,
      clock_font: Number(e.clock_font) || 0,
      show_seconds: !!e.show_seconds,
      show_date: !1 !== e.show_date,
      chime_enabled: !1 !== e.chime_enabled,
      chime_volume: null == e.chime_volume ? 45 : T(Number(e.chime_volume), 0, 100),
      brightness: null == e.brightness ? 70 : T(Number(e.brightness), 0, 100),
      theme: c[e.theme] ? e.theme : "crimson",
    }),
      (w.clock.dirty = !1),
      (w.clock.saving = !1));
  }
  function ae() {
    return (location.hash || "").replace(/^#\/?/, "").replace(/\/+$/, "");
  }
  function se(e) {
    var t = location.pathname
      .replace(/\/setup\/?$/, "/")
      .replace(/\/index\.html$/, "/");
    history.replaceState(null, "", t + location.search + "#/" + e);
  }
  async function ne(e) {
    /* The old Feeds page is part of Content now. */
    if ("feeds" === e) {
      e = "content";
      se(e);
    }
    ("clock" === w.route &&
      "clock" !== e &&
      (w.clock.brightnessTimer &&
        w.clock.draft &&
        (clearTimeout(w.clock.brightnessTimer),
        (w.clock.brightnessTimer = 0),
        ve(w.clock.draft.brightness)),
      clearTimeout(w.clock.brightnessTimer),
      (w.clock.draft = null),
      (w.clock.dirty = !1),
      (w.clock.saving = !1),
      w.config && B(w.config.theme)),
      ["content", "feeds"].includes(w.route) &&
        w.route !== e &&
        ((w.content.draft = null),
        (w.content.dirty = !1),
        (w.content.saving = !1)),
      (w.route = e),
      we(),
      X(),
      _e(),
      document.body.classList.toggle("is-setup", "setup" === e),
      re());
    var t = g("#view");
    (t && (t.innerHTML = b),
      await ee(e, !1),
      w.route === e && (ce(), window.scrollTo(0, 0)));
  }
  async function ie() {
    if (w.booted) {
      var e = ae(),
        a = e;
      (t.includes(a) || (a = "overview"),
        (e && t.includes(e)) || ("overview" !== e && se(a)),
        await ne(a));
    }
  }
  function re() {
    (y(".tabs .tab, .bottom-tabs a").forEach(function (e) {
      var t = e.getAttribute("data-route") === w.route;
      (e.classList.toggle("on", t),
        t
          ? e.setAttribute("aria-current", "page")
          : e.removeAttribute("aria-current"));
    }),
      document.body.classList.toggle("is-setup", "setup" === w.route));
  }
  function oe() {
    if (!w.wiz || (!w.wiz.done && !w.wiz.step)) {
      var e = w.config || {},
        t = (w.timezones && w.timezones.items) || [],
        a = "";
      try {
        a = Intl.DateTimeFormat().resolvedOptions().timeZone || "";
      } catch (e) {}
      var s = function (e) {
          return t.some(function (t) {
            return t.id === e;
          });
        },
        n = e.tz && s(e.tz) ? e.tz : a && s(a) ? a : (t[0] && t[0].id) || "UTC";
      w.wiz = {
        step: 1,
        lang: e.lang || (w.languages && w.languages.default) || "en",
        name: e.device_name || (w.status && w.status.device_name) || "Kukushka",
        ssid: "",
        password: "",
        showPw: !1,
        tz: n,
        error: "",
        scanning: !1,
        connecting: !1,
        done: !1,
        result: null,
        scan: w.scan.slice(),
      };
    }
  }
  function languageSettings() {
    const current = w.config?.lang || w.status?.lang || "en";
    const languages = w.languages?.items || o;
    const options = languages.map(({ code, name }) =>
      `<option value="${k(code)}"${code === current ? " selected" : ""}>${k(name)}</option>`
    ).join("");
    return `<section class="panel" style="margin-top:16px">
      <div class="panel-head"><span class="panel-title">${l10n.text("Language settings")}</span></div>
      <div class="panel-body"><div class="field">
        <label for="interface-language">${l10n.text("Interface language")}</label>
        <select class="input" id="interface-language">${options}</select>
        <p class="hint">${l10n.text("Web pages are available in English and Russian.")}</p>
      </div><button class="btn primary" type="button" data-action="save-language">${l10n.text("Save language")}</button></div>
    </section>`;
  }

  function ce() {
    (t.includes(w.route) || (w.route = "overview"),
      document.body.classList.toggle("is-setup", "setup" === w.route),
      re(),
      clearInterval(w.tgTimer),
      (w.tgTimer =
        "telegram" === w.route ? setInterval(tgPoll, 3000) : 0));
    var e,
      n,
      i,
      r,
      u,
      b,
      y,
      T,
      D,
      H,
      B,
      W,
      j,
      G = g("#view");
    G &&
      ("overview" === w.route
        ? (G.innerHTML =
            ((e = M()),
            (n = e.s),
            (i = e.wifi),
            (r = e.time),
            (u = e.alarms),
            (b = w.config || {}),
            (y = n.fw || (w.version && w.version.fw) || "—"),
            (T = n.build || (w.version && w.version.build) || "—"),
            (D = u.next),
            (H = le(
              "",
              l10n.text("Overview"),
              "",
              l10n.markup('<a class="btn ghost" href="#/clock">Edit clock face</a><button class="btn" type="button" data-action="overview-refresh">Refresh</button>'),
            )),
            (B =
              l10n.markup('<div class="status-grid"><article class="stat-card time-card wide"><div class="stat-k"><span>Device time</span><span class="') +
              (r.synced ? "dot ok" : "dot warn") +
              '"></span></div><div class="time-inline"><div class="stat-v big" data-live="device-hms">' +
              k(r.hms || "--:--:--") +
              '</div><span class="tz-chip" data-live="timezone">' +
              k(r.tz || b.tz || "—") +
              '</span></div><div class="stat-sub"><span data-live="device-date">' +
              k(E(r.date_iso)) +
              '</span><span class="sep">·</span>' +
              (r.synced ? l10n.text("Time synced") : l10n.text("Waiting for time sync")) +
              l10n.markup('</div></article><article class="stat-card"><div class="stat-k">Firmware</div><div class="stat-v" data-live="fw">') +
              k(y) +
              l10n.markup('</div><div class="stat-sub">Build <span class="mono" data-live="build">') +
              k(T) +
              l10n.markup('</span><span class="sep">·</span>Generation ') +
              k(n.generation || "—") +
              l10n.markup('</div></article><article class="stat-card"><div class="stat-k">Uptime</div><div class="stat-v" data-live="uptime">') +
              k(S(n.uptime_s)) +
              l10n.markup('</div><div class="stat-sub">Since the last reboot</div></article><article class="stat-card"><div class="stat-k"><span>Wi-Fi</span><span class="wifi-state ') +
              L(i.state) +
              '" data-live="wifi-state">' +
              C(i.state) +
              '</span></div><div class="stat-v small" data-live="wifi-ssid">' +
              k(i.ssid || l10n.text("Not connected")) +
              '</div><div class="stat-line"><span class="lbl">IP</span><span class="val" data-live="wifi-ip">' +
              k(i.ip || "—") +
              l10n.markup('</span></div><div class="stat-line"><span class="lbl">Signal</span><span class="val"><span data-live="wifi-bars">') +
              A(i.rssi) +
              '</span> <span data-live="wifi-rssi">' +
              k(N(i.rssi)) +
              l10n.markup('</span></span></div></article><article class="stat-card"><div class="stat-k">Memory</div><div class="mem-row"><div class="mem-item"><span class="mem-k">Internal free</span><span class="mem-v" data-live="heap">') +
              k(z(n.heap_internal == null ? n.heap_free : n.heap_internal)) +
              l10n.markup('</span></div><div class="mem-item"><span class="mem-k">PSRAM free</span><span class="mem-v" data-live="psram">') +
              k(z(n.psram_free)) +
              l10n.markup('</span></div></div><div class="stat-sub">Internal RAM and PSRAM available to the firmware</div></article><article class="stat-card wide"><div class="stat-k"><span>Device</span><span class="muted">') +
              (w.setup && w.setup.completed
                ? l10n.text("Setup complete")
                : l10n.text("Setup needed")) +
              '</span></div><div class="stat-v small" data-live="device-name">' +
              k(n.device_name || b.device_name || "Kukushka") +
              l10n.markup('</div><div class="stat-sub">Language <span data-live="lang">') +
              k(P(n.lang || b.lang)) +
              l10n.markup('</span><span class="sep">·</span>Timezone <span data-live="timezone">') +
              k(r.tz || b.tz || "—") +
              l10n.markup('</span><span class="sep">·</span>Next alarm <span data-live="next-alarm">') +
              k(
                D
                  ? x(D.hour) +
                      ":" +
                      x(D.minute) +
                      (D.label ? " · " + D.label : "")
                  : l10n.text("No alarms"),
              ) +
              "</span></div></article></div>"),
            (W =
              l10n.markup('<section class="panel actions-panel"><div class="panel-head"><span class="panel-title">Quick actions</span><span class="panel-meta">Device commands</span></div><div class="panel-body" style="display:block"><div class="action-row"><div class="action-copy"><b>Reboot the clock</b><span>Restart the firmware and reconnect in a few seconds.</span></div><button class="btn" type="button" data-action="reboot">Reboot</button></div><div class="action-row"><div class="action-copy"><b>Factory reset</b><span>Erase settings and alarms, then return to first-run AP mode.</span></div><button class="btn danger" type="button" data-action="factory-reset">Factory reset</button></div></div></section>')),
            (j =
              l10n.markup('<section class="panel preview-panel" aria-label="Device screen"><div class="panel-head"><span class="panel-title">Device screen</span><span class="panel-meta">240 × 135</span></div><div class="device-frame"><canvas id="screen-canvas" width="240" height="135" aria-label="The clock’s current 240 by 135 screen"></canvas></div><div class="preview-meta"><span class="live stale" id="preview-state"><span class="dot"></span>Connecting…</span><button class="btn ghost sm" type="button" data-action="preview-refresh" title="Capture one frame; the clock does not stream video">Refresh</button></div></section><div class="preview-aside-note"><b>Next alarm</b><br>') +
              (D
                ? k(x(D.hour) + ":" + x(D.minute)) +
                  " · " +
                  k(D.label || l10n.text("Alarm")) +
                  ' · <span data-live="next-alarm-in">' +
                  k(_(D.in_s)) +
                  "</span>"
                : l10n.text("No alarms scheduled.")) +
              ' <a href="#/alarms" style="color:var(--accent);white-space:nowrap">Manage →</a></div><div class="preview-aside-note content-snapshot" id="ov-content-snapshot">' +
              Pe() +
              "</div>"),
            H +
              (w.setup && w.setup.needed
                ? l10n.markup('<div class="alert" style="margin-bottom:16px"><span class="alert-body"><span class="alert-code">Setup incomplete</span>Finish the four-step setup to connect the clock to your Wi-Fi and set its timezone. <a href="#/setup" style="color:var(--accent)">Open setup →</a></span></div>')
                : "") +
              '<div class="page-split overview-layout"><aside class="split-aside">' +
              j +
              '</aside><div class="stack">' +
              B +
              W +
              "</div></div>"))
        : "clock" === w.route
          ? (G.innerHTML = (function () {
              var e = w.clock.draft || {},
                t = F(e.theme),
                a = w.clock.dirty,
                s =
                  '<span class="save-state' +
                  (a ? " dirty" : "") +
                  '">' +
                  (a ? l10n.text("Unsaved changes") : l10n.text("Changes apply on save")) +
                  l10n.markup('</span><button class="btn ghost" type="button" data-action="clock-reset">Reset</button><button class="btn primary" type="button" data-action="clock-save">') +
                  (w.clock.saving
                    ? l10n.markup('<span class="spinner"></span>Saving…')
                    : l10n.text("Save to clock")) +
                  "</button>",
                n = le(l10n.text("Display / Typography"), l10n.text("Clock face"), "", s),
                i =
                  l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Display</span><span class="panel-meta">Live config</span></div><div class="panel-body"><div class="switch-row"><div class="row-copy"><div class="row-title">Clock format</div><div class="row-sub">12-hour or 24-hour display</div></div><div class="segmented" role="group" aria-label="Clock format"><button type="button" class="seg ') +
                  (24 === e.clock_format ? "on" : "") +
                  '" data-action="clock-format" data-value="24" aria-pressed="' +
                  (24 === e.clock_format) +
                  '">24 h</button><button type="button" class="seg ' +
                  (12 === e.clock_format ? "on" : "") +
                  '" data-action="clock-format" data-value="12" aria-pressed="' +
                  (12 === e.clock_format) +
                  l10n.markup('">12 h</button></div></div><div class="switch-row"><div class="row-copy"><div class="row-title">Show seconds</div><div class="row-sub">Adds seconds to the main clock</div></div><label class="switch"><input type="checkbox" data-clock-toggle="show_seconds" ') +
                  (e.show_seconds ? "checked" : "") +
                  l10n.markup(' aria-label="Show seconds"><span class="track"></span></label></div><div class="switch-row"><div class="row-copy"><div class="row-title">Show date</div><div class="row-sub">Date line under the digits</div></div><label class="switch"><input type="checkbox" data-clock-toggle="show_date" ') +
                  (e.show_date ? "checked" : "") +
                  l10n.markup(' aria-label="Show date"><span class="track"></span></label></div><div class="switch-row"><div class="row-copy"><div class="row-title">Hourly signal</div><div class="row-sub">BBC six pips at the top of the hour</div><button class="btn sm ghost" type="button" data-action="chime-test" style="margin-top:8px">Test signal</button></div><label class="switch"><input type="checkbox" data-clock-toggle="chime_enabled" ') +
                  (e.chime_enabled ? "checked" : "") +
                  l10n.markup(' aria-label="Hourly signal"><span class="track"></span></label></div><div class="control-block"><div class="control-head"><span class="control-title">Signal volume</span><span class="control-value" id="clock-chime-volume-val">') +
                  e.chime_volume +
                  '<small>%</small></span></div><input class="range" type="range" min="5" max="100" step="5" value="' +
                  e.chime_volume +
                  l10n.markup('" data-clock-range="chime_volume" aria-label="Hourly signal volume"><p class="hint">Saved when you let go. Use Test signal to hear it.</p></div><div class="control-block"><div class="control-head"><span class="control-title">Brightness</span><span class="control-value" id="clock-brightness-val">') +
                  e.brightness +
                  '<small>%</small></span></div><input class="range" type="range" min="0" max="100" step="1" value="' +
                  e.brightness +
                  l10n.markup('" data-clock-range="brightness" aria-label="Display brightness"><p class="hint">Saved automatically after you stop moving the slider.</p></div></div></section>'),
                r =
                  l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Display theme</span><span class="panel-meta" id="clock-theme-name">') +
                  k(t.label) +
                  l10n.markup('</span></div><div class="panel-body"><div class="theme-grid" role="group" aria-label="Display theme">') +
                  Object.entries(c)
                    .map(function ([id, theme]) {
                      const selected = e.theme === id;
                      return (
                        '<button type="button" class="theme-opt ' +
                        (selected ? "on" : "") +
                        '" data-action="clock-theme" data-theme="' + id +
                        '" aria-pressed="' + selected +
                        '"><span class="theme-face" aria-hidden="true" style="--face-bg:' + theme.bg +
                        ';--face-digits:' + theme.digits +
                        ';--face-muted:' + theme.muted +
                        ';--face-rule:' + theme.rule +
                        '"><span class="theme-face-brand">' + l10n.text("Kukushka 2.0") + '</span>' +
                        '<span class="theme-face-time">23:57</span>' +
                        l10n.markup('<span class="theme-face-date">MON, 14 DEC</span></span>') +
                        '<span class="theme-name">' + k(theme.label) + '</span></button>'
                      );
                    })
                    .join("") +
                  "</div></div></section>";
              return (
                n +
                '<div class="page-split clock-layout"><div class="stack">' +
                i +
                l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Typography</span></div><div class="panel-body"><div class="font-grid" role="group" aria-label="Clock font">') +
                renderFontOptions(e.clock_font) +
                l10n.markup('</div></div></section></div><aside class="split-aside"><section class="panel preview-panel" aria-label="Device screen"><div class="panel-head"><span class="panel-title">Device screen</span><span class="panel-meta">240 × 135</span></div><div class="device-frame"><canvas id="screen-canvas" width="240" height="135" aria-label="The clock’s current 240 by 135 screen"></canvas></div><div class="preview-meta"><span class="live stale" id="preview-state"><span class="dot"></span>Connecting…</span><button class="btn ghost sm" type="button" data-action="preview-refresh" title="Capture one frame; the clock does not stream video">Refresh</button></div></section>') +
                r +
                "</aside></div>"
              );
            })())
          : ["content", "feeds"].includes(w.route)
            ? ((G.innerHTML = (function () {
                w.content.draft || Ce();
                var e = w.content.draft,
                  t = w.content.data || {},
                  a = !!t.busy,
                  feedsPage = false,
                  s = le(
                    feedsPage ? l10n.text("Feeds / RSS & Atom") : l10n.text("Content / News, weather & currencies"),
                    feedsPage ? l10n.text("Feeds") : l10n.text("Content"),
                    feedsPage
                      ? l10n.text("Manage the news sources for your clock.")
                      : l10n.text("News, weather and currency data for their clock screens."),
                    '<span class="save-state content-save-state' +
                      (w.content.dirty ? " dirty" : "") +
                      '">' +
                      (w.content.dirty
                        ? l10n.text("Unsaved changes")
                        : l10n.text("Changes apply on save")) +
                      '</span><button class="btn primary" type="button" data-action="content-save">' +
                      (w.content.saving
                        ? l10n.markup('<span class="spinner"></span>Saving…')
                        : feedsPage ? l10n.text("Save feed settings") : l10n.text("Save content settings")) +
                      "</button>",
                  ),
                  newsPanels = renderFeeds(e, t.news, a),
                  c =
                    l10n.markup('<section class="panel content-panel"><div class="panel-head"><span class="panel-title">Weather</span><div class="panel-actions"><span class="panel-meta">') +
                    k(e.weather.city || l10n.text("No city")) +
                    '</span><button class="btn sm ghost" type="button" data-action="content-refresh" data-what="weather" data-content-refresh="weather"' +
                    (a ? " disabled" : "") +
                    l10n.markup('>Refresh now</button></div></div><div class="panel-body"><div class="field"><label for="content-weather-city">City</label><input class="input" id="content-weather-city" data-content-field="weather.city" value="') +
                    k(e.weather.city) +
                    l10n.markup('" placeholder="Tbilisi" autocomplete="off"></div><div class="field-row"><div class="field"><label for="content-weather-lat">Latitude</label><input class="input" id="content-weather-lat" type="number" step="any" min="-90" max="90" data-content-field="weather.lat" value="') +
                    k(e.weather.lat) +
                    l10n.markup('"></div><div class="field"><label for="content-weather-lon">Longitude</label><input class="input" id="content-weather-lon" type="number" step="any" min="-180" max="180" data-content-field="weather.lon" value="') +
                    k(e.weather.lon) +
                    l10n.markup('"></div></div><div class="field-row"><div class="field"><label for="content-weather-units">Units</label><select class="input" id="content-weather-units" data-content-field="weather.units"><option value="metric"') +
                    ("metric" === e.weather.units ? " selected" : "") +
                    l10n.markup('>Metric · °C</option><option value="imperial"') +
                    ("imperial" === e.weather.units ? " selected" : "") +
                    l10n.markup('>Imperial · °F</option></select></div><div class="field"><label for="content-weather-interval">Refresh interval</label><div class="input-suffix"><input class="input" id="content-weather-interval" type="number" min="5" max="1440" data-content-field="weather.interval_min" value="') +
                    k(e.weather.interval_min) +
                    '"><span>min</span></div></div></div><div id="content-weather-live">' +
                    Re(t.weather) +
                    "</div></div></section>",
                  l = e.fx.pairs.length
                    ? e.fx.pairs
                        .map(function (e, t) {
                          return (
                            '<span class="pair-chip">' +
                            k(e) +
                            '<button type="button" data-action="content-remove-pair" data-index="' +
                            t +
                            '" aria-label="Remove ' +
                            k(e) +
                            '" title="Remove ' +
                            k(e) +
                            '">&times;</button></span>'
                          );
                        })
                        .join("")
                    : '<span class="hint">No pairs yet.</span>',
                  d =
                    e.fx.pairs.length < 6
                      ? l10n.markup('<form class="inline-add compact" id="content-add-pair-form"><input class="input" id="new-fx-pair" maxlength="3" placeholder="GBP" aria-label="Add currency pair" autocomplete="off"><button class="btn sm" type="submit">Add pair</button></form>')
                      : '<p class="hint">Six pairs is the maximum.</p>',
                  u =
                    l10n.markup('<section class="panel content-panel"><div class="panel-head"><span class="panel-title">Currencies</span><div class="panel-actions"><span class="panel-meta">FX</span><button class="btn sm ghost" type="button" data-action="content-refresh" data-what="fx" data-content-refresh="fx"') +
                    (a ? " disabled" : "") +
                    l10n.markup('>Refresh now</button></div></div><div class="panel-body"><div class="field-row"><div class="field"><label for="content-fx-base">Base currency</label><input class="input" id="content-fx-base" maxlength="3" data-content-field="fx.base" data-uppercase="1" value="') +
                    k(e.fx.base) +
                    l10n.markup('" placeholder="USD" autocomplete="off"></div><div class="field"><label for="content-fx-interval">Refresh interval</label><div class="input-suffix"><input class="input" id="content-fx-interval" type="number" min="5" max="1440" data-content-field="fx.interval_min" value="') +
                    k(e.fx.interval_min) +
                    l10n.markup('"><span>min</span></div></div></div><div class="content-subhead"><span>Pairs</span><span>') +
                    e.fx.pairs.length +
                    ' / 6</span></div><div class="pair-list">' +
                    l +
                    "</div>" +
                    d +
                    quickPairs(e.fx) +
                    '<div id="content-fx-live">' +
                    De(t.fx) +
                    "</div></div></section>";
                return (
                  s +
                  '<div class="content-busy" id="content-busy"' +
                  (a ? "" : " hidden") +
                  '><span class="spinner"></span>Refreshing in the background…</div>' +
                  '<div class="content-panels">' + c + u + "</div>" + newsPanels
                );
              })()),
              (function () {
                var t = g("#content-add-pair-form");
                t &&
                  t.addEventListener("submit", function (e) {
                    (e.preventDefault(),
                      (function () {
                        var e = w.content.draft;
                        if (!e) return;
                        if (e.fx.pairs.length >= 6)
                          return void U(
                            "Six currency pairs is the maximum.",
                            "error",
                          );
                        var t = g("#new-fx-pair"),
                          a = (t ? t.value : "").trim().toUpperCase();
                        if (!/^[A-Z]{3}$/.test(a))
                          return void U(
                            "Use a three-letter currency code, for example GBP.",
                            "error",
                          );
                        if (a === String(e.fx.base).toUpperCase())
                          return void U(
                            "The base currency cannot also be a pair.",
                            "error",
                          );
                        if (-1 !== e.fx.pairs.indexOf(a))
                          return void U(
                            "That pair is already in the list.",
                            "error",
                          );
                        (e.fx.pairs.push(a), He(), ce());
                      })());
                  });
              })(),
              Oe())
            : "alarms" === w.route
              ? (G.innerHTML = (function () {
                  var e,
                    t = w.alarms.slice().sort(function (e, t) {
                      return (
                        60 * (Number(e.hour) || 0) +
                        (Number(e.minute) || 0) -
                        (60 * (Number(t.hour) || 0) + (Number(t.minute) || 0))
                      );
                    }),
                    a = t.length < 16,
                    s = le(
                      l10n.text("Schedule / Alarms"),
                      l10n.text("Alarms"),
                      "Wake up without the internet. Up to 16 alarms live in the clock’s own memory.",
                      '<button class="btn primary" type="button" data-action="alarm-add"' +
                        (a ? "" : " disabled") +
                        ' title="' +
                        (a ? l10n.text("Add an alarm") : "Limit of 16 alarms reached") +
                        l10n.markup('">Add alarm</button>'),
                    ),
                    n = w.alarmsError
                      ? l10n.markup('<div class="alert" style="margin-bottom:14px"><span class="alert-body"><span class="alert-code">Alarms unavailable</span>') +
                        k(w.alarmsError) +
                        l10n.markup(' <button class="btn sm" type="button" data-action="alarms-retry" style="margin-left:8px">Retry</button></span></div>')
                      : "";
                  e =
                    w.alarmsLoading && !t.length
                      ? l10n.markup('<div class="loading" style="min-height:220px"><span class="spinner"></span>Loading alarms…</div>')
                      : t.length
                        ? '<div class="alarm-list">' +
                          t.map(me).join("") +
                          '</div><div class="alarm-note"><span class="count">' +
                          t.length +
                          " of 16 alarms</span><span>Labels up to 24 characters · snooze 1–30 min</span></div>"
                        : '<div class="empty-state">' +
                          d +
                          l10n.markup('<h3>No alarms yet</h3><p>The clock can wake you without a phone or a cloud account. Add the first alarm and it will ring on the device itself.</p><button class="btn primary" type="button" data-action="alarm-add">Add alarm</button></div>');
                  var i = M().alarms.next,
                    r = M().time.tz || (w.config && w.config.tz) || "—",
                    o =
                      l10n.markup('<aside class="split-aside alarms-aside"><section class="panel"><div class="panel-head"><span class="panel-title">Next ring</span><span class="panel-meta">Device schedule</span></div><div class="panel-body">') +
                      (i
                        ? '<div class="stat-v big" style="color:var(--accent)">' +
                          x(i.hour) +
                          ":" +
                          x(i.minute) +
                          '</div><div class="stat-sub">' +
                          k(i.label || l10n.text("Alarm")) +
                          " · " +
                          k(_(i.in_s)) +
                          "</div>"
                        : l10n.markup('<div class="stat-v small">No enabled alarms</div><div class="stat-sub">Add one and the clock will wake on its own.</div>')) +
                      '<div class="stat-line" style="margin-top:14px"><span class="lbl">TZ</span><span class="val">' +
                      k(r) +
                      l10n.markup('</span></div></div></section><div class="preview-aside-note"><b>Test ring</b> plays the alarm on the device immediately. Use it to check volume and melody with the clock in front of you.</div><div class="preview-aside-note"><b>Alarm rules.</b> Up to 16 alarms, labels up to 24 characters, snooze 1–30 minutes. Schedules use the clock’s timezone.</div></aside>');
                  return (
                    s +
                    n +
                    '<div class="page-split alarms-page"><div class="stack">' +
                    e +
                    "</div>" +
                    o +
                    "</div>"
                  );
                })())
              : "telegram" === w.route
                ? ((G.innerHTML = tgPage()),
                  w.telegram || tgLoad(!0),
                  tgTick())
                : "network" === w.route
                ? ((G.innerHTML = (function () {
                    var e = M(),
                      t = e.wifi,
                      a = w.config || {},
                      s = R(),
                      n = w.scan || [],
                      i =
                        n.find(function (e) {
                          return e.ssid === w.scanSelected;
                        }) || null,
                      r = le(
                        l10n.text("Connectivity / Network"),
                        l10n.text("Network"),
                        "The clock can join your home Wi-Fi and stay reachable at kukushka.local. It also keeps its own access point.",
                        l10n.markup('<button class="btn ghost" type="button" data-action="network-refresh">Refresh</button><button class="btn primary" type="button" data-action="wifi-scan"') +
                          (w.scanBusy ? " disabled" : "") +
                          ">" +
                          (w.scanBusy
                            ? l10n.markup('<span class="spinner"></span>Scanning…')
                            : l10n.text("Scan networks")) +
                          "</button>",
                      ),
                      o = w.netError
                        ? '<div class="alert" style="margin-bottom:16px"><span class="alert-body"><span class="alert-code">' +
                          k(w.netError.code || "network_error") +
                          "</span>" +
                          k(w.netError.message) +
                          '</span><button class="btn sm ghost" type="button" data-action="net-error-dismiss">Dismiss</button></div>'
                        : "",
                      c =
                        l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Current connection</span><span class="wifi-state ') +
                        L(t.state) +
                        '" data-live="wifi-state">' +
                        C(t.state) +
                        '</span></div><div class="panel-body"><div class="stat-line"><span class="lbl">SSID</span><span class="val" data-live="wifi-ssid">' +
                        k(t.ssid || l10n.text("Not connected")) +
                        '</span></div><div class="stat-line"><span class="lbl">IP</span><span class="val" data-live="wifi-ip">' +
                        k(t.ip || "—") +
                        l10n.markup('</span></div><div class="stat-line"><span class="lbl">Signal</span><span class="val"><span data-live="wifi-bars">') +
                        A(t.rssi) +
                        '</span> <span data-live="wifi-rssi">' +
                        k(N(t.rssi)) +
                        '</span></span></div><div class="stat-line"><span class="lbl">Mode</span><span class="val">' +
                        k(t.mode || "—") +
                        '</span></div><div class="stat-line"><span class="lbl">TZ</span><span class="val" data-live="timezone">' +
                        k(e.time.tz || a.tz || "—") +
                        "</span></div>" +
                        ("connected" === t.state
                          ? l10n.markup('<div style="margin-top:16px"><button class="btn sm danger" type="button" data-action="wifi-disconnect">Disconnect from Wi-Fi</button></div>')
                          : "") +
                        "</div></section>",
                      d =
                        l10n.markup('<section class="ap-card"><div class="ap-head"><span class="panel-title">Access point</span><span class="ap-badge"><span class="dot"></span>AP MODE</span></div><dl class="ap-facts"><div class="ap-fact"><dt>SSID</dt><dd class="mono" data-live="ap-ssid">') +
                        k(s.ssid) +
                        l10n.markup('</dd></div><div class="ap-fact"><dt>Password</dt><dd class="mono" data-live="ap-password">') +
                        k(s.password) +
                        l10n.markup('</dd></div><div class="ap-fact" style="grid-column:1/-1"><dt>Address</dt><dd class="mono" data-live="ap-ip">') +
                        k(s.ip) +
                        l10n.markup('</dd></div></dl><p class="ap-note">The AP stays available in setup mode. Use it when the home network is not reachable.</p></section>'),
                      u = n.length
                        ? n
                            .map(function (e) {
                              var t = e.ssid === w.scanSelected;
                              return (
                                '<div class="net-row' +
                                (t ? " selected" : "") +
                                '"><div class="net-name">' +
                                (e.auth
                                  ? l10n.markup('<span class="lock" title="Password protected">') +
                                    l +
                                    "</span>"
                                  : l10n.markup('<span class="lock" title="Open network">') +
                                    h +
                                    "</span>") +
                                "<span>" +
                                k(e.ssid) +
                                '</span></div><div class="net-meta">' +
                                (e.channel
                                  ? "ch " + k(e.channel) + " · "
                                  : "") +
                                k(N(e.rssi)) +
                                '</div><div class="net-right">' +
                                A(e.rssi) +
                                '<button class="btn sm" type="button" data-action="wifi-select" data-ssid="' +
                                k(e.ssid) +
                                '">' +
                                (t ? l10n.text("Selected") : l10n.text("Connect")) +
                                "</button></div></div>"
                              );
                            })
                            .join("")
                        : l10n.markup('<div class="wifi-empty">No networks in the last scan.<br>Run a scan to look for 2.4 GHz networks nearby.</div>'),
                      p = i
                        ? '<div class="connect-panel"><div class="connect-head"><b>' +
                          k(i.ssid) +
                          l10n.markup('</b><button class="btn sm ghost" type="button" data-action="wifi-cancel">Cancel</button></div><form class="connect-form" id="wifi-connect-form"><div class="input-group"><input class="input" id="wifi-password" type="') +
                          (w.netPwVisible ? "text" : "password") +
                          '" value="' +
                          k(w.netPw) +
                          '" autocomplete="current-password" spellcheck="false" placeholder="' +
                          (i.auth
                            ? l10n.text("Wi-Fi password")
                            : l10n.text("Open network — no password")) +
                          '" aria-label="Wi-Fi password for ' +
                          k(i.ssid) +
                          '"><button class="affix-btn" type="button" data-action="wifi-pw-toggle">' +
                          (w.netPwVisible ? l10n.text("Hide") : l10n.text("Show")) +
                          l10n.markup('</button></div><button class="btn primary" type="submit">Connect</button></form><p class="hint" style="margin-top:9px">') +
                          (i.auth
                            ? "The clock joins the network and keeps the access point available until it succeeds."
                            : l10n.text("This network is open; no password is required.")) +
                          "</p></div>"
                        : "",
                      v =
                        l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Nearby networks</span><span class="panel-meta">') +
                        (n.length
                          ? n.length + " found · strongest first"
                          : l10n.text("No scan yet")) +
                        '</span></div><div class="net-list">' +
                        u +
                        "</div>" +
                        p +
                        "</section>",
                      m =
                        l10n.markup('<div class="grid-2"><section class="panel"><div class="panel-head"><span class="panel-title">Local addresses</span><span class="panel-meta">No cloud</span></div><div class="panel-body"><div class="hint-line">Home network <span class="code-inline">http://kukushka.local</span></div><div class="hint-line" style="margin-top:8px">Access point <span class="code-inline">http://') +
                        k(s.ip) +
                        l10n.markup('</span></div><p class="hint" style="margin-top:10px">The mDNS name works when this phone or computer is on the same home network as the clock. The AP address works whenever you are connected to the clock’s own Wi-Fi.</p></div></section><section class="panel"><div class="panel-head"><span class="panel-title">Last network error</span><span class="panel-meta">This session</span></div><div class="panel-body">') +
                        (w.netError
                          ? '<div class="alert"><span class="alert-body"><span class="alert-code">' +
                            k(w.netError.code || "error") +
                            "</span>" +
                            k(w.netError.message) +
                            "</span></div>"
                          : '<p class="muted" style="font-size:12px;line-height:1.6">No errors since this page was opened. Scan and connect events are reported here.</p>') +
                        "</div></section></div>";
                    return (
                      r +
                      o +
                      '<div class="grid-2" style="margin-bottom:16px">' +
                      c +
                      d +
                      "</div>" +
                      v +
                      '<div style="margin-top:16px">' +
                      m +
                      "</div>"
                    );
                  })()),
                  (function () {
                    var e = g("#wifi-password");
                    e &&
                      e.addEventListener("input", function () {
                        w.netPw = e.value;
                      });
                    var t = g("#wifi-connect-form");
                    t &&
                      t.addEventListener("submit", function (e) {
                        (e.preventDefault(),
                          (async function () {
                            var e = w.scanSelected;
                            if (!e) return;
                            var t = g("#wifi-password"),
                              a = t ? t.value : w.netPw;
                            w.netPw = a;
                            var s = g('#wifi-connect-form [type="submit"]');
                            s &&
                              ((s.disabled = !0),
                              (s.innerHTML =
                                l10n.markup('<span class="spinner"></span>Connecting…')));
                            try {
                              await I("/wifi/connect", {
                                method: "POST",
                                body: { ssid: e, password: a },
                              });
                              await waitForWifi(e, false);
                              w.netError = null;
                              w.netPw = "";
                              w.netPwVisible = false;
                              w.scanSelected = null;
                              U(l10n.text("Connected to ") + e, "success", 4e3);
                              try { await K(true); } catch (err) {}
                              if (w.route === "network") ce();
                            } catch (e) {
                              ((w.netError = {
                                code: e.code || "wifi_connect_failed",
                                message: e.message || l10n.text("Could not connect."),
                              }),
                                "network" === w.route &&
                                  (ce(),
                                  setTimeout(function () {
                                    var e = g("#wifi-password");
                                    e && e.focus();
                                  }, 30)));
                            }
                          })());
                      });
                  })())
                : "system" === w.route
                  ? (G.innerHTML = (function () {
                      var e = M(),
                        t = e.s,
                        a = e.time,
                        s = w.config || {},
                        n = w.version || {},
                        i = le(
                          l10n.text("Device / System"),
                          l10n.text("System"),
                          l10n.text("Build information and the two switches that always matter: reboot and erase."),
                          l10n.markup('<button class="btn ghost" type="button" data-action="system-refresh">Refresh</button>'),
                        ),
                        r =
                          l10n.markup('<div class="sys-grid"><div class="sys-card"><div class="k">Firmware</div><div class="v">') +
                          k(n.fw || t.fw || "—") +
                          l10n.markup('</div><div class="s">Kukushka generation ') +
                          k(n.generation || t.generation || "—") +
                          l10n.markup('</div></div><div class="sys-card"><div class="k">Build date</div><div class="v">') +
                          k(n.build || t.build || "—") +
                          l10n.markup('</div><div class="s">From the device build</div></div><div class="sys-card"><div class="k">ESP-IDF</div><div class="v">') +
                          k(n.idf || "—") +
                          l10n.markup('</div><div class="s">Framework version</div></div><div class="sys-card"><div class="k">Uptime</div><div class="v" data-live="uptime">') +
                          k(S(t.uptime_s)) +
                          l10n.markup('</div><div class="s">Since last reboot</div></div><div class="sys-card"><div class="k">Internal RAM</div><div class="v" data-live="heap">') +
                          k(z(t.heap_internal == null ? t.heap_free : t.heap_internal)) +
                          l10n.markup('</div><div class="s">Free heap inside the chip</div></div><div class="sys-card"><div class="k">PSRAM free</div><div class="v" data-live="psram">') +
                          k(z(t.psram_free)) +
                          l10n.markup('</div><div class="s">External memory</div></div><div class="sys-card"><div class="k">CPU temperature</div><div class="v" data-live="temp">') + (null == t.temp_c ? "—" : Number(t.temp_c).toFixed(1) + " °C") + l10n.markup('</div><div class="s">Die sensor</div></div><div class="sys-card"><div class="k">Device name</div><div class="v" style="font-size:20px" data-live="device-name">') +
                          k(t.device_name || s.device_name || "Kukushka") +
                          l10n.markup('</div><div class="s">Language <span data-live="lang">') +
                          k(P(t.lang || s.lang)) +
                          l10n.markup('</span></div></div><div class="sys-card"><div class="k">Timezone</div><div class="v" style="font-size:18px" data-live="timezone">') +
                          k(a.tz || s.tz || "—") +
                          l10n.markup('</div><div class="s">Device local time</div></div><div class="sys-card"><div class="k">Web API</div><div class="v">v1</div><div class="s">Local HTTP · no cloud</div></div></div>'),
                        o =
                          l10n.markup('<section class="panel" style="margin-top:16px"><div class="panel-head"><span class="panel-title">Maintenance</span><span class="panel-meta">These commands act immediately</span></div><div class="panel-body"><div class="action-row"><div class="action-copy"><b>Reboot</b><span>Restart the firmware. Settings and alarms are kept.</span></div><button class="btn" type="button" data-action="reboot">Reboot</button></div><div class="action-row"><div class="action-copy"><b>Factory reset</b><span>Erase settings and alarms, then return to AP setup mode.</span></div><button class="btn danger" type="button" data-action="factory-reset">Factory reset</button></div></div></section><div class="info-note" style="margin-top:16px">') +
                          m +
                          l10n.markup("<span>This interface is embedded in the firmware and served by the clock itself. It works without an internet connection.</span></div>"),
                        u =
                          l10n.markup('<section class="panel" style="margin-top:16px"><div class="panel-head"><span class="panel-title">Security</span><span class="panel-meta">HTTP Basic auth</span></div><div class="panel-body"><div class="action-row"><div class="action-copy"><b>Admin password</b><span>The local API is locked with the password shown on the clock screen. Replace it with your own 8–16 character password.</span></div><button class="btn" type="button" data-action="change-password">Change password</button></div><div class="action-row"><div class="action-copy"><b>This browser tab</b><span>The password is kept in this tab only and sent with every API request. Signing out locks the interface again.</span></div><button class="btn ghost" type="button" data-action="sign-out">Sign out</button></div></div></section>');
                      return i + languageSettings() + r + o + u;
                    })())
                  : "setup" === w.route &&
                    ((G.innerHTML = (function () {
                      if (w.wiz && w.wiz.done)
                        return (function () {
                          var e = w.wiz,
                            t = e.result || {},
                            a = R(),
                            s = (w.status && w.status.wifi) || {},
                            n = s.state || t.state || "ap",
                            i = s.ip || t.ip || null,
                            r = "connected" === n && !!i,
                            o =
                              !r &&
                              ("connecting" === n || (!t.state && !!e.ssid)),
                            c = s.ssid || e.ssid || null,
                            l = r || !e.ssid ? v : h,
                            d = r
                              ? l10n.text("You’re connected")
                              : o
                                ? l10n.text("Connecting to Wi-Fi")
                                : l10n.text("Setup saved"),
                            u = r
                              ? l10n.markup("The clock has joined <strong>") +
                                k(c) +
                                l10n.markup("</strong> and is reachable on your home network.")
                              : o
                                ? l10n.markup("The clock is joining <strong>") +
                                  k(c) +
                                  l10n.markup("</strong>. Keep this page open; it updates automatically.")
                                : l10n.text("The clock kept its own access point because no Wi-Fi network was selected."),
                            p = "";
                          p = r
                            ? l10n.markup('<div class="success-fact"><div class="k">Network</div><div class="v">') +
                              k(c) +
                              l10n.markup('</div></div><div class="success-fact"><div class="k">IP address</div><div class="v mono">') +
                              k(i) +
                              l10n.markup('</div></div><div class="success-fact"><div class="k">Local URL</div><div class="v mono">http://kukushka.local</div></div><div class="success-fact"><div class="k">Timezone</div><div class="v">') +
                              k(e.tz) +
                              "</div></div>"
                            : o
                              ? l10n.markup('<div class="success-fact"><div class="k">Network</div><div class="v">') +
                                k(c) +
                                l10n.markup('</div></div><div class="success-fact"><div class="k">IP address</div><div class="v">Waiting for DHCP…</div></div><div class="success-fact"><div class="k">Device name</div><div class="v">') +
                                k(e.name || "Kukushka") +
                                l10n.markup('</div></div><div class="success-fact"><div class="k">Timezone</div><div class="v">') +
                                k(e.tz) +
                                "</div></div>"
                              : l10n.markup('<div class="success-fact"><div class="k">Network</div><div class="v">AP mode</div></div><div class="success-fact"><div class="k">AP address</div><div class="v mono">') +
                                k(a.ip) +
                                l10n.markup('</div></div><div class="success-fact"><div class="k">Device name</div><div class="v">') +
                                k(e.name || "Kukushka") +
                                l10n.markup('</div></div><div class="success-fact"><div class="k">Timezone</div><div class="v">') +
                                k(e.tz) +
                                "</div></div>";
                          var m = "";
                          m = r
                            ? '<div class="success-guidance" style="border-left-color:var(--accent);background:#0b0b0b;color:var(--muted)"><b>Next:</b> open <span class="mono">http://' +
                              k(i) +
                              '</span> or <span class="mono">http://kukushka.local</span> from any device on the same Wi-Fi.</div>'
                            : o
                              ? '<div class="success-guidance"><b>Still in AP mode.</b> The clock’s access point stays available until it joins <b>' +
                                k(c) +
                                '</b>. If this takes too long, reconnect to <span class="mono">' +
                                k(a.ssid) +
                                "</span> and try again.</div>"
                              : '<div class="success-guidance"><b>Still in AP mode.</b> Connect to <b>' +
                                k(a.ssid) +
                                '</b> with password <span class="mono">' +
                                k(a.password) +
                                '</span>, then open <span class="mono">http://' +
                                k(a.ip) +
                                "</span>. Add home Wi-Fi later from the Network page.</div>";
                          var f = r ? "http://" + i : "http://" + a.ip,
                            b = r ? l10n.text("Open at ") + i : l10n.text("Open at ") + a.ip;
                          return (
                            l10n.markup('<div class="setup-shell"><div class="setup-head"><div class="eyebrow">First-run setup</div><h1>Setup complete</h1></div><section class="panel"><div class="wizard-body"><div class="setup-success"><div class="success-icon">') +
                            l +
                            "</div><h2>" +
                            d +
                            "</h2><p>" +
                            u +
                            '</p><div class="success-facts">' +
                            p +
                            "</div>" +
                            m +
                            l10n.markup('<div class="success-actions"><a class="btn primary" href="#/overview">Open overview</a><a class="btn" href="') +
                            k(f) +
                            '">' +
                            k(b) +
                            l10n.markup('</a><a class="btn ghost" href="#/network">Network settings</a></div></div></div></section></div>')
                          );
                        })();
                      var e = w.wiz;
                      e || (oe(), (e = w.wiz));
                      var t,
                        a = R(),
                        s = (w.timezones && w.timezones.items) || [],
                        n =
                          w.languages &&
                          w.languages.items &&
                          w.languages.items.length
                            ? w.languages.items
                            : o,
                        i = [l10n.text("Language"), l10n.text("Device"), "Wi-Fi", l10n.text("Time")]
                          .map(function (t, a) {
                            var s = a + 1;
                            return (
                              (a
                                ? '<span class="step-line" aria-hidden="true"></span>'
                                : "") +
                              '<div class="step ' +
                              (e.step === s ? "on" : e.step > s ? "done" : "") +
                              '"><span class="step-num"><span>' +
                              s +
                              '</span></span><span class="step-label">' +
                              t +
                              "</span></div>"
                            );
                          })
                          .join("");
                      t =
                        1 === e.step
                          ? (function (e, t) {
                              return (
                                l10n.markup('<h2 class="wizard-step-title">Choose your language</h2><p class="wizard-step-sub">Choose the language for the clock and web interface.</p><div class="lang-grid" role="group" aria-label="Language">') +
                                t
                                  .map(function (t) {
                                    var a = t.code === e.lang;
                                    return (
                                      '<button type="button" class="lang-opt' +
                                      (a ? " on" : "") +
                                      '" data-action="setup-lang" data-lang="' +
                                      k(t.code) +
                                      '" aria-pressed="' +
                                      a +
                                      '"><span class="lang-code">' +
                                      k(t.code) +
                                      '</span><span class="lang-native">' +
                                      k(t.name) +
                                      '</span><span class="lang-check" aria-hidden="true"></span></button>'
                                    );
                                  })
                                  .join("") +
                                "</div>"
                              );
                            })(e, n)
                          : 2 === e.step
                            ? (function (e) {
                                var t = e.name || "";
                                return (
                                  l10n.markup('<h2 class="wizard-step-title">Name your clock</h2><p class="wizard-step-sub">This name appears on the status screen and in the web interface. You can change it later.</p><div class="field"><label for="device-name">Device name</label><input class="input" id="device-name" maxlength="32" autocomplete="off" spellcheck="false" value="') +
                                  k(t) +
                                  '"><div class="char-count" id="name-count">' +
                                  t.length +
                                  '/32</div></div><div class="device-preview-line"><span>On boot:</span><strong id="device-preview">' +
                                  k(t || "Kukushka") +
                                  l10n.markup('</strong><span>2.0</span></div><p class="hint" style="margin-top:10px">Up to 32 characters. Keep it short so it fits the 240 × 135 status screen.</p>')
                                );
                              })(e)
                            : 3 === e.step
                              ? (function (e) {
                                  var t = e.scan || [],
                                    a =
                                      t.find(function (t) {
                                        return t.ssid === e.ssid;
                                      }) || null,
                                    s = t.length
                                      ? t
                                          .map(function (t) {
                                            return (
                                              '<button type="button" class="wifi-row' +
                                              (t.ssid === e.ssid ? " on" : "") +
                                              '" data-action="setup-wifi" data-ssid="' +
                                              k(t.ssid) +
                                              '"><span class="ssid">' +
                                              (t.auth
                                                ? '<span class="lock">' +
                                                  l +
                                                  "</span>"
                                                : '<span class="lock">' +
                                                  h +
                                                  "</span>") +
                                              "<span>" +
                                              k(t.ssid) +
                                              '</span></span><span class="rssi-col">' +
                                              (t.channel
                                                ? "ch " + k(t.channel) + " · "
                                                : "") +
                                              k(N(t.rssi)) +
                                              "</span><span>" +
                                              A(t.rssi) +
                                              "</span></button>"
                                            );
                                          })
                                          .join("")
                                      : l10n.markup('<div class="wifi-empty">No networks cached yet.<br>Scan to look for 2.4 GHz Wi-Fi networks.</div>');
                                  return (
                                    l10n.markup('<h2 class="wizard-step-title">Connect to Wi-Fi</h2><p class="wizard-step-sub">Pick the network the clock should join at home. You can also skip this and keep the clock in AP mode.</p><div class="wifi-step-head"><span class="hint">') +
                                    (t.length
                                      ? t.length +
                                        " network" +
                                        (1 === t.length ? "" : "s") +
                                        " found"
                                      : l10n.text("Scanning can take up to 6 seconds.")) +
                                    '</span><button class="btn sm" type="button" data-action="setup-scan"' +
                                    (e.scanning ? " disabled" : "") +
                                    ">" +
                                    (e.scanning
                                      ? l10n.markup('<span class="spinner"></span>Scanning…')
                                      : l10n.text("Scan networks")) +
                                    l10n.markup('</button></div><div class="wifi-list" aria-label="Available networks">') +
                                    s +
                                    '</div><div class="wifi-note">' +
                                    f +
                                    l10n.markup("<span><strong>2.4 GHz only.</strong> Kukushka’s radio does not support 5 GHz networks. Move closer to the router if your network is missing.</span></div>") +
                                    (a
                                      ? '<div class="field setup-pw"><label for="setup-wifi-pw">Password for ' +
                                        k(a.ssid) +
                                        '</label><div class="input-group"><input class="input" id="setup-wifi-pw" type="' +
                                        (e.showPw ? "text" : "password") +
                                        '" value="' +
                                        k(e.password) +
                                        '" autocomplete="current-password" spellcheck="false" placeholder="' +
                                        (a.auth
                                          ? l10n.text("Wi-Fi password")
                                          : l10n.text("Open network — leave blank")) +
                                        '"><button class="affix-btn" type="button" data-action="setup-toggle-pw">' +
                                        (e.showPw ? l10n.text("Hide") : l10n.text("Show")) +
                                        '</button></div><p class="hint">' +
                                        (a.auth
                                          ? "The password is sent over the clock’s local connection and saved in its NVS memory."
                                          : "This network is open; no password is needed.") +
                                        "</p></div>"
                                      : "") +
                                    l10n.markup('<button type="button" class="skip-link-btn" data-action="setup-skip-wifi">Skip Wi-Fi for now — stay in AP mode</button>')
                                  );
                                })(e)
                              : (function (e, t) {
                                  t.length ||
                                    (t = [
                                      {
                                        id: "UTC",
                                        label: "UTC",
                                        offset: "UTC+0",
                                      },
                                    ]);
                                  var a = t.some(function (t) {
                                      return t.id === e.tz;
                                    }),
                                    s = t
                                      .map(function (t) {
                                        return (
                                          '<option value="' +
                                          k(t.id) +
                                          '"' +
                                          (t.id === e.tz ? " selected" : "") +
                                          ">" +
                                          k(t.label) +
                                          " — " +
                                          k(t.offset || "") +
                                          "</option>"
                                        );
                                      })
                                      .join("");
                                  a ||
                                    (s =
                                      '<option value="' +
                                      k(e.tz) +
                                      '" selected>' +
                                      k(e.tz) +
                                      "</option>" +
                                      s);
                                  var n = t.find(function (t) {
                                    return t.id === e.tz;
                                  });
                                  return (
                                    l10n.markup('<h2 class="wizard-step-title">Set the timezone</h2><p class="wizard-step-sub">The clock keeps time offline and uses this timezone for the face and for alarm schedules.</p><div class="field"><label for="setup-tz">Timezone</label><select class="input" id="setup-tz">') +
                                    s +
                                    l10n.markup('</select></div><div class="tz-current"><span>Current time in <b id="tz-name">') +
                                    k(n ? n.label : e.tz) +
                                    '</b></span><strong id="tz-preview">' +
                                    k(O(e.tz)) +
                                    l10n.markup('</strong></div><p class="hint" style="margin-top:10px">Offsets come from the device’s timezone list. Daylight saving is handled by the clock firmware.</p>') +
                                    (e.ssid
                                      ? l10n.markup('<p class="hint" style="margin-top:10px">After Connect, the clock saves the settings and joins <strong>') +
                                        k(e.ssid) +
                                        l10n.markup("</strong>. The AP stays available until it succeeds.</p>")
                                      : l10n.markup('<p class="hint" style="margin-top:10px">No Wi-Fi selected. Setup will finish in AP mode; you can add a network later from the Network page.</p>'))
                                  );
                                })(e, s);
                      var r =
                          4 === e.step
                            ? e.ssid
                              ? l10n.text("Connect")
                              : l10n.text("Finish setup")
                            : l10n.text("Continue"),
                        c =
                          l10n.markup('<section class="ap-card setup-ap" aria-label="Access point details"><div class="ap-head"><span class="panel-title">You are on the clock’s own Wi-Fi</span><span class="ap-badge"><span class="dot"></span>AP MODE</span></div><dl class="ap-facts"><div class="ap-fact"><dt>Network</dt><dd class="mono" data-live="ap-ssid">') +
                          k(a.ssid) +
                          l10n.markup('</dd></div><div class="ap-fact"><dt>Password</dt><dd class="mono" data-live="ap-password">') +
                          k(a.password) +
                          l10n.markup('</dd></div><div class="ap-fact"><dt>IP address</dt><dd class="mono" data-live="ap-ip">') +
                          k(a.ip) +
                          l10n.markup('</dd></div></dl><p class="ap-note">Served by the clock — no internet needed.</p></section>'),
                        d = e.error
                          ? '<div class="form-error" role="alert" style="margin-top:16px">' +
                            k(e.error) +
                            "</div>"
                          : "";
                      return (
                        l10n.markup('<div class="setup-shell"><div class="setup-head"><div class="eyebrow">First-run setup</div><h1>Set up your Kukushka</h1><p>Language, name, Wi-Fi, timezone.</p></div>') +
                        c +
                        l10n.markup('<div class="stepper" aria-label="Setup progress">') +
                        i +
                        '</div><section class="panel"><div class="wizard-body">' +
                        t +
                        d +
                        '</div><div class="wizard-foot"><button class="btn ghost" type="button" data-action="setup-back"' +
                        (1 === e.step || e.connecting ? " disabled" : "") +
                        l10n.markup('>Back</button><span class="wizard-count">Step ') +
                        e.step +
                        ' of 4</span><div class="wizard-foot-actions">' +
                        (3 !== e.step || e.ssid
                          ? ""
                          : l10n.markup('<button class="btn ghost" type="button" data-action="setup-skip-wifi">Skip Wi-Fi</button>')) +
                        '<button class="btn primary" type="button" data-action="setup-next"' +
                        (e.connecting ? " disabled" : "") +
                        ">" +
                        (e.connecting
                          ? l10n.markup('<span class="spinner"></span>Connecting…')
                          : r) +
                        "</button></div></div></section></div>"
                      );
                    })()),
                    (function () {
                      var e = w.wiz;
                      if (!e || e.done) return;
                      var t = g("#device-name");
                      t &&
                        (t.addEventListener("input", function () {
                          e.name = t.value;
                          var a = g("#name-count");
                          a && (a.textContent = t.value.length + "/32");
                          var s = g("#device-preview");
                          s && (s.textContent = t.value || "Kukushka");
                        }),
                        t.addEventListener("keydown", function (e) {
                          "Enter" === e.key && (e.preventDefault(), be());
                        }));
                      var a = g("#setup-wifi-pw");
                      a &&
                        (a.addEventListener("input", function () {
                          e.password = a.value;
                        }),
                        a.addEventListener("keydown", function (e) {
                          "Enter" === e.key && (e.preventDefault(), be());
                        }));
                      var s = g("#setup-tz");
                      s &&
                        s.addEventListener("change", function () {
                          e.tz = s.value;
                          var t = g("#tz-preview");
                          t && (t.textContent = O(s.value));
                          var a = (
                              (w.timezones && w.timezones.items) ||
                              []
                            ).find(function (e) {
                              return e.id === s.value;
                            }),
                            n = g("#tz-name");
                          n && (n.textContent = a ? a.label : s.value);
                        });
                    })()),
      Z(),
      a[w.route] ? J() : X(),
      s[w.route] ? Ee() : _e());
  }
  const clockFonts = [
    "PT Sans Narrow",
    "PT Sans",
    "Roboto Condensed",
    "Barlow Condensed",
  ];

  function renderFontOptions(selectedFont) {
    return clockFonts
      .map((name, index) => {
        const selected = index === selectedFont;
        return (
          '<button type="button" class="font-card' +
          (selected ? " on" : "") +
          '" data-action="clock-font" data-font="' +
          index +
          '" aria-pressed="' +
          selected +
          '"><span class="font-sample clock-font-' +
          index +
          '" aria-hidden="true">23:57</span><span class="font-name">' +
          name +
          "</span></button>"
        );
      })
      .join("");
  }

  function le(e, t, a, s) {
    return (
      '<div class="page-head"><div>' +
      (e ? '<div class="eyebrow">' + k(e) + "</div>" : "") +
      "<h1>" +
      k(t) +
      "</h1>" +
      (a ? '<p class="page-sub">' + a + "</p>" : "") +
      "</div>" +
      (s ? '<div class="page-actions">' + s + "</div>" : "") +
      "</div>"
    );
  }
  function de() {
    ((w.clock.dirty = !0),
      y(".save-state").forEach(function (e) {
        ((e.textContent = l10n.text("Unsaved changes")), e.classList.add("dirty"));
      }));
  }
  function ue() {
    y(".save-state").forEach(function (e) {
      ((e.textContent = w.clock.dirty
        ? l10n.text("Unsaved changes")
        : l10n.text("Changes apply on save")),
        e.classList.toggle("dirty", w.clock.dirty));
    });
  }
  function pe() {
    var e = w.clock.draft,
      t = g("#clock-brightness-val");
    t && e && (t.innerHTML = e.brightness + "<small>%</small>");
  }
  async function ve(e) {
    w.clock.brightnessBusy = !0;
    var t = w.config ? w.config.brightness : null;
    try {
      var a = await I("/config", { method: "PATCH", body: { brightness: e } });
      w.config = a;
    } catch (e) {
      w.clock.draft && (w.clock.draft.brightness = null == t ? 70 : t);
      var s = g('[data-clock-range="brightness"]');
      (s && w.clock.draft && (s.value = w.clock.draft.brightness), pe());
    } finally {
      w.clock.brightnessBusy = !1;
    }
  }
  function me(e) {
    var t = (function (e) {
        var t = Number(e.hour) || 0,
          a = Number(e.minute) || 0;
        return 12 === (w.config && w.config.clock_format)
          ? { text: x(t % 12 || 12) + ":" + x(a), mer: t >= 12 ? "PM" : "AM" }
          : { text: x(t) + ":" + x(a), mer: "" };
      })(e),
      a = !Array.isArray(e.days) || !e.days.length || !!e.one_shot,
      s = e.label || l10n.text("Alarm");
    return (
      '<article class="alarm-row' +
      (e.enabled ? "" : " off") +
      '" data-alarm-row="' +
      k(e.id) +
      '"><div class="alarm-time">' +
      t.text +
      (t.mer ? '<span class="mer">' + t.mer + "</span>" : "") +
      '</div><div class="alarm-main"><div class="alarm-label">' +
      k(s) +
      '</div><div class="alarm-days"><span>' +
      k(D(e.days, a)) +
      '</span><span class="tag ' +
      (e.enabled ? "accent" : "") +
      '" data-alarm-state>' +
      (e.enabled ? l10n.text("On") : l10n.text("Off")) +
      l10n.markup('</span></div><div class="alarm-extra">Melody ') +
      (Number(e.melody) + 1) +
      l10n.markup("<span>·</span>Snooze ") +
      (e.snooze_min || 5) +
      l10n.markup(' min</div></div><div class="alarm-actions"><label class="switch alarm-switch" title="Enable alarm"><input type="checkbox" data-alarm-toggle="') +
      k(e.id) +
      '" ' +
      (e.enabled ? "checked" : "") +
      ' aria-label="Enable ' +
      k(s) +
      '"><span class="track"></span></label><button class="icon-btn test-btn" type="button" data-action="alarm-test" data-id="' +
      k(e.id) +
      '" title="Test ring" aria-label="Test ring ' +
      k(s) +
      '">' +
      d +
      '</button><button class="icon-btn" type="button" data-action="alarm-edit" data-id="' +
      k(e.id) +
      '" title="Edit alarm" aria-label="Edit ' +
      k(s) +
      '">' +
      u +
      '</button><button class="icon-btn danger" type="button" data-action="alarm-del" data-id="' +
      k(e.id) +
      '" title="Delete alarm" aria-label="Delete ' +
      k(s) +
      '">' +
      p +
      "</button></div></article>"
    );
  }
  async function fe(e, t) {
    t && (t.disabled = !0);
    try {
      (await I("/alarms/" + e + "/test", { method: "POST" }),
        U("Test ring started on the clock", "success"));
      try {
        await K(!0);
      } catch (e) {}
    } catch (e) {
    } finally {
      t && t.isConnected && (t.disabled = !1);
    }
  }
  function he(e) {
    if (!e && w.alarms.length >= 16)
      U("Alarm limit reached — delete one first.", "error");
    else {
      var t = !!e,
        a = M().time,
        s = String(a.hhmm || "")
          .split(":")
          .map(Number),
        n = e ? e.hour : isFinite(s[0]) ? (s[0] + 1) % 24 : 7,
        o = e ? e.minute : isFinite(s[1]) ? s[1] : 30,
        c = e && Array.isArray(e.days) ? e.days.map(Number) : [];
      ((g("#modal-root").innerHTML =
        '<div class="modal-backdrop" id="alarm-backdrop"><div class="modal" role="dialog" aria-modal="true" aria-labelledby="alarm-dialog-title"><div class="modal-head"><div><h2 id="alarm-dialog-title">' +
        (t ? l10n.text("Edit alarm") : l10n.text("Add alarm")) +
        l10n.markup('</h2><div class="modal-sub">Saved on the clock</div></div><button type="button" class="modal-close" aria-label="Close dialog">&times;</button></div><form id="alarm-form"><div class="modal-body"><div class="field"><label for="alarm-hour">Time</label><div class="time-inputs"><input class="time-input" id="alarm-hour" type="number" inputmode="numeric" min="0" max="23" value="') +
        x(n) +
        l10n.markup('" aria-label="Hour"><span class="time-colon">:</span><input class="time-input" id="alarm-minute" type="number" inputmode="numeric" min="0" max="59" value="') +
        x(o) +
        l10n.markup('" aria-label="Minute"></div><div class="time-hint">24-hour time · the clock uses its own timezone</div></div><div class="field"><span class="field-label">Repeat</span><div class="days" id="alarm-days" role="group" aria-label="Days of the week">') +
        i
          .map(function (e, t) {
            var a = -1 !== c.indexOf(t);
            return (
              '<button type="button" class="day-btn' +
              (a ? " on" : "") +
              '" data-day="' +
              t +
              '" aria-pressed="' +
              a +
              '" aria-label="' +
              r[t] +
              '">' +
              e[0] +
              "</button>"
            );
          })
          .join("") +
        '</div><div class="days-hint"><span id="alarm-days-hint">' +
        (c.length ? D(c, !1) : l10n.text("Once — no repeat")) +
        l10n.markup('</span><span>S S M T W T F</span></div></div><div class="field"><label for="alarm-label">Label <span class="muted">(optional)</span></label><input class="input" id="alarm-label" maxlength="24" autocomplete="off" placeholder="Wake up" value="') +
        k((e && e.label) || "") +
        '"><div class="char-count" id="alarm-label-count">' +
        String(((e && e.label) || "").length) +
        l10n.markup('/24</div></div><div class="field-row"><div class="field"><label for="alarm-snooze">Snooze (minutes)</label><input class="input" id="alarm-snooze" type="number" min="1" max="30" value="') +
        ((e && e.snooze_min) || 5) +
        l10n.markup('"></div><div class="field"><label for="alarm-melody">Melody</label><select class="input" id="alarm-melody">') +
        [0, 1, 2]
          .map(function (t) {
            return (
              '<option value="' +
              t +
              '"' +
              (Number(e && e.melody) === t ? " selected" : "") +
              l10n.markup(">Melody ") +
              (t + 1) +
              (0 === t ? " (default)" : "") +
              "</option>"
            );
          })
          .join("") +
        l10n.markup('</select></div></div><p class="hint">Melody choices are placeholders in this slice; the clock uses its built-in tone.</p><div class="toggle-line"><span>Enabled</span><label class="switch"><input type="checkbox" id="alarm-enabled" ') +
        (e ? (e.enabled ? "checked" : "") : "checked") +
        '><span class="track"></span></label></div><div class="form-error" id="alarm-form-error" hidden></div></div><div class="modal-foot"><div>' +
        (t
          ? l10n.markup('<button type="button" class="btn sm" data-test="1">Test ring</button>')
          : "") +
        l10n.markup('</div><div class="right"><button type="button" class="btn ghost" data-close="1">Cancel</button><button type="submit" class="btn primary" id="alarm-save">') +
        (t ? l10n.text("Save alarm") : l10n.text("Add alarm")) +
        "</button></div></div></form></div></div>"),
        document.body.classList.add("modal-open"));
      var l = g("#alarm-backdrop"),
        d = g("#alarm-form"),
        u = g("#alarm-form-error"),
        p = g("#alarm-label");
      (l.addEventListener("click", function (e) {
        e.target === l && m();
      }),
        g(".modal-close", l).addEventListener("click", m),
        g("[data-close]", l).addEventListener("click", m));
      var v = g("[data-test]", l);
      (v &&
        v.addEventListener("click", function () {
          fe(e.id, v);
        }),
        y(".day-btn", l).forEach(function (e) {
          e.addEventListener("click", function () {
            var t = "true" !== e.getAttribute("aria-pressed");
            (e.setAttribute("aria-pressed", String(t)),
              e.classList.toggle("on", t));
            var a = y(".day-btn.on", l).map(function (e) {
              return Number(e.dataset.day);
            });
            g("#alarm-days-hint").textContent = a.length
              ? D(a, !1)
              : l10n.text("Once — no repeat");
          });
        }),
        p.addEventListener("input", function () {
          g("#alarm-label-count").textContent = p.value.length + "/24";
        }),
        d.addEventListener("submit", async function (a) {
          (a.preventDefault(), (u.hidden = !0));
          var s = Number(g("#alarm-hour").value),
            n = Number(g("#alarm-minute").value),
            i = Number(g("#alarm-snooze").value),
            r = p.value.trim().slice(0, 24),
            o = y(".day-btn.on", l)
              .map(function (e) {
                return Number(e.dataset.day);
              })
              .sort();
          if (!Number.isInteger(s) || s < 0 || s > 23)
            return f("Hour must be between 0 and 23.");
          if (!Number.isInteger(n) || n < 0 || n > 59)
            return f("Minute must be between 0 and 59.");
          if (!Number.isInteger(i) || i < 1 || i > 30)
            return f("Snooze must be between 1 and 30 minutes.");
          var c = {
              hour: s,
              minute: n,
              days: o,
              label: r,
              enabled: g("#alarm-enabled").checked,
              snooze_min: i,
              melody: Number(g("#alarm-melody").value),
            },
            d = g("#alarm-save");
          d.disabled = !0;
          try {
            (t
              ? await I("/alarms/" + e.id, { method: "PATCH", body: c })
              : await I("/alarms", { method: "POST", body: c }),
              U(t ? l10n.text("Alarm updated") : l10n.text("Alarm added"), "success"),
              we(),
              await Y(),
              "alarms" === w.route && ce());
          } catch (e) {
            ((d.disabled = !1), f(e.message || l10n.text("Could not save the alarm.")));
          }
        }),
        setTimeout(function () {
          var e = g("#alarm-hour");
          e && e.focus();
        }, 20));
    }
    function m() {
      we();
    }
    function f(e) {
      ((u.hidden = !1), (u.textContent = e));
    }
  }
  function be() {
    var e = w.wiz;
    if (e && !e.connecting) {
      if (((e.error = ""), 2 === e.step)) {
        if (!e.name.trim())
          return ((e.error = l10n.text("Give your clock a name.")), void ce());
        if (e.name.trim().length > 32)
          return (
            (e.error = "The device name must be 32 characters or fewer."),
            void ce()
          );
        e.name = e.name.trim();
      }
      if (3 === e.step && e.ssid) {
        var t = (e.scan || []).find(function (t) {
          return t.ssid === e.ssid;
        });
        if (t && t.auth && !e.password)
          return (
            (e.error =
              "Enter the Wi-Fi password for " +
              e.ssid +
              ", or skip Wi-Fi for now."),
            void ce()
          );
      }
      4 !== e.step
        ? ((e.step += 1), ce())
        : (async function () {
            var e = w.wiz;
            if (!e || e.connecting) return;
            if (!e.tz) return ((e.error = l10n.text("Choose a timezone.")), void ce());
            ((e.connecting = !0), (e.error = ""), ce());
            var t = {
              lang: e.lang,
              device_name: (e.name || "").trim() || "Kukushka",
              tz: e.tz,
            };
            e.ssid && (t.wifi = { ssid: e.ssid, password: e.password || "" });
            try {
              var a = await I("/setup/complete", {
                method: "POST",
                body: t,
                timeout: 12e3,
              });
              if (a.state === "connecting") {
                a = await waitForWifi(t.wifi.ssid, true);
              }
              ((w.setup = Object.assign({}, w.setup || {}, {
                needed: !1,
                completed: !0,
              })),
                (w.config = Object.assign({}, w.config || {}, {
                  device_name: t.device_name,
                  lang: t.lang,
                  tz: t.tz,
                })),
                l10n.set(t.lang, true),
                (e.done = !0),
                (e.result = a || {}),
                (e.connecting = !1),
                U(l10n.text("Setup saved to the clock"), "success"),
                ce());
              try {
                await K(!0);
              } catch (e) {}
            } catch (t) {
              ((e.connecting = !1),
                (e.error =
                  t.message ||
                  l10n.text("Setup could not be completed. Check the details and try again.")),
                ce());
            }
          })();
    }
  }
  function we() {
    var e = g("#modal-root");
    (e && (e.innerHTML = ""), document.body.classList.remove("modal-open"));
  }
  function ge(e) {
    return new Promise(function (t) {
      ((g("#modal-root").innerHTML =
        '<div class="modal-backdrop" id="confirm-backdrop"><div class="modal" role="dialog" aria-modal="true" aria-labelledby="confirm-title"><div class="modal-head"><h2 id="confirm-title">' +
        k(e.title || l10n.text("Confirm")) +
        l10n.markup('</h2><button type="button" class="modal-close" aria-label="Close dialog">&times;</button></div><div class="modal-body"><div class="confirm-row"><div class="confirm-icon">') +
        f +
        '</div><div class="modal-desc">' +
        k(e.message || "") +
        l10n.markup('</div></div></div><div class="modal-foot"><div></div><div class="right"><button type="button" class="btn ghost" data-cancel="1">Cancel</button><button type="button" class="btn ') +
        (e.danger ? "danger" : "primary") +
        '" data-ok="1">' +
        k(e.confirmLabel || l10n.text("Confirm")) +
        "</button></div></div></div></div>"),
        document.body.classList.add("modal-open"));
      var a = g("#confirm-backdrop"),
        s = !1;
      function n(e) {
        s || ((s = !0), we(), t(e));
      }
      (a.addEventListener("click", function (e) {
        e.target === a && n(!1);
      }),
        g(".modal-close", a).addEventListener("click", function () {
          n(!1);
        }),
        g("[data-cancel]", a).addEventListener("click", function () {
          n(!1);
        }),
        g("[data-ok]", a).addEventListener("click", function () {
          n(!0);
        }),
        setTimeout(function () {
          var e = g("[data-ok]", a);
          e && e.focus();
        }, 20));
    });
  }
  async function ye() {
    var e = w.status && w.status.ringing;
    if (e && e.alarm_id) {
      var t = g("#ring-snooze");
      t && (t.disabled = !0);
      try {
        (await I("/alarms/" + e.alarm_id + "/snooze", {
          method: "POST",
          body: { minutes: 5 },
        }),
          w.status && (w.status.ringing = null),
          V(),
          U(l10n.text("Snoozed for 5 minutes"), "success"));
        try {
          await K(!0);
        } catch (e) {}
      } catch (e) {
      } finally {
        t && (t.disabled = !1);
      }
    } else U("No ringing alarm to snooze.", "error");
  }
  async function ke() {
    var e = w.status && w.status.ringing,
      t = e && e.alarm_id ? "/alarms/" + e.alarm_id + "/stop" : "/alarms/stop",
      a = g("#ring-stop");
    a && (a.disabled = !0);
    try {
      (await I(t, { method: "POST" }),
        w.status && (w.status.ringing = null),
        V(),
        U(l10n.text("Alarm stopped"), "success"));
      try {
        await K(!0);
      } catch (e) {}
    } catch (e) {
    } finally {
      a && (a.disabled = !1);
    }
  }
  async function xe() {
    var e = g("#retry-btn");
    e && ((e.disabled = !0), (e.textContent = "Retrying…"));
    try {
      (await K(!0),
        w.config ||
          ((w.config = await I("/config", { silent: !0 })),
          B(w.config && w.config.theme)),
        w.setup || (w.setup = await I("/setup", { silent: !0 })),
        await ee(w.route, !0),
        ce(),
        U("Reconnected to the clock", "success", 2600));
    } catch (e) {
      (W(), U("The clock is still unreachable", "error"));
    } finally {
      e && ((e.disabled = !1), (e.textContent = l10n.text("Retry")));
    }
  }
  function Te(e) {
    return "imperial" === e ? "°F" : "°C";
  }
  function Se(e, t) {
    return null == e || "" === e || isNaN(Number(e))
      ? "—"
      : Number(e).toFixed(null == t ? 1 : t);
  }
  function ze(e) {
    if (!e) return "Never";
    var t = Math.max(0, Math.floor(Date.now() / 1e3 - Number(e)));
    if (t < 45) return "Just now";
    if (t < 3600) return Math.floor(t / 60) + " min ago";
    if (t < 86400) return Math.floor(t / 3600) + " h ago";
    try {
      return new Intl.DateTimeFormat("en-GB", {
        day: "numeric",
        month: "short",
        timeZone: "UTC",
      }).format(new Date(1e3 * Number(e)));
    } catch (e) {
      return "—";
    }
  }
  function Ne(e) {
    return n[Number(e)] || l10n.text("Unknown conditions");
  }
  const tickerControls = [
    ["passes", l10n.text("Passes per headline"), 1, 5],
    ["first_speed", l10n.text("First pass (px/s)"), 10, 240],
    ["speed", l10n.text("Later passes (px/s)"), 10, 120],
    ["gap_s", l10n.text("Pause between headlines (s)"), 0, 60],
  ];

  function renderFeeds(draft, newsStatus, busy) {
    const { news, ticker } = draft;
    if (!news.profiles.length) {
      return l10n.markup('<div class="content-empty">Feed settings are unavailable. Reload the page to retry.</div>');
    }
    const active = w.content.config?.news?.profile || news.profile;
    const choices = news.profiles.map(profile =>
      `<option value="${k(profile.id)}" ${profile.id === news.profile ? "selected" : ""}>${k(profile.label)}</option>`
    ).join("");
    const sources = news.feeds.map((feed, i) => {
      const label = feed.url === feed.preset_url
        ? feed.preset_name
        : feed.url ? `${l10n.text("Custom source")} ${i + 1}` : `${l10n.text("Source")} ${i + 1}`;
      return `<div class="feed-editor">
        <label for="feed-url-${i}">${k(label)}</label>
        <input class="input" id="feed-url-${i}" data-feed-url="${i}" type="url" maxlength="190"
               value="${k(feed.url)}" placeholder="https://example.com/rss.xml" autocomplete="off" spellcheck="false">
        <div class="feed-edit-actions">
          ${feed.preset_url ? `<button type="button" class="btn sm ghost" data-action="feed-restore" data-index="${i}" aria-label="Restore ${k(feed.preset_name)}">${l10n.text("Restore")}</button>` : ""}
          <label class="switch"><input type="checkbox" data-feed-toggle="${i}" ${feed.enabled ? "checked" : ""}
            aria-label="Enable ${k(label)}"><span class="track"></span></label>
        </div>
      </div>`;
    }).join("");
    const controls = tickerControls.map(([field, label, min, max]) =>
      `<div class="field"><label for="ticker-${field}">${label}</label>
        <input class="input" type="number" min="${min}" max="${max}" step="1" id="ticker-${field}"
               data-content-field="ticker.${field}" value="${k(ticker[field])}"></div>`
    ).join("");
    return `<div class="feeds-layout">
      <section class="panel content-panel">
        <div class="panel-head"><span class="panel-title">${l10n.text("News sources")}</span>
          <button class="btn sm ghost" type="button" data-action="content-refresh" data-what="news" data-content-refresh="news"
                  ${busy || active !== news.profile ? "disabled" : ""}>${l10n.text("Refresh now")}</button>
        </div>
        <div class="panel-body">
          <div class="field"><label for="feed-language">${l10n.text("News language")}</label>
            <select class="input" id="feed-language">${choices}</select></div>
          <p class="hint">${l10n.text("The clock fetches enabled feeds for the saved language. Replace any URL with your own RSS or Atom feed.")}</p>
          <div class="feed-list">${sources}</div>
          <div class="field-row content-fields">
            <div class="field"><label for="content-news-keywords">${l10n.text("Keywords")}</label>
              <input class="input" id="content-news-keywords" maxlength="96" data-content-field="news.keywords" value="${k(news.keywords)}"></div>
            <div class="field"><label for="content-news-stopwords">${l10n.text("Stopwords")}</label>
              <input class="input" id="content-news-stopwords" maxlength="96" data-content-field="news.stopwords" value="${k(news.stopwords)}"></div>
          </div>
          <div class="field"><label for="content-news-interval">${l10n.text("Refresh interval (min)")}</label>
            <input class="input" id="content-news-interval" type="number" min="5" max="1440"
                   data-content-field="news.interval_min" value="${k(news.interval_min)}"></div>
          ${active === news.profile ? `<div id="content-news-live">${Me(newsStatus)}</div>` :
            l10n.markup('<p class="hint">Save to switch the clock to this language.</p>')}
        </div>
      </section>
      <section class="panel content-panel">
        <div class="panel-head"><span class="panel-title">${l10n.text("News ticker")}</span>
          <label class="switch"><input type="checkbox" data-content-toggle="ticker.enabled" ${ticker.enabled ? "checked" : ""}
            aria-label="${l10n.text("Enable news ticker")}"><span class="track"></span></label>
        </div>
        <div class="panel-body">
          <div class="ticker-fields">${controls}</div>
          <p class="hint">${l10n.text("Up to 30 new headlines in any 24 hours. When there is no headline to show, the clock uses the whole screen.")}</p>
        </div>
      </section>
    </div>`;
  }

  function Ae(e) {
    var t = e || {},
      a = t.news || {},
      s = t.weather || {},
      n = t.fx || {},
      i = t.ticker || {},
      o = Array.isArray(n.pairs)
        ? n.pairs
            .map(function (e) {
              return String(e || "").toUpperCase();
            })
            .filter(function (e) {
              return /^[A-Z]{3}$/.test(e);
            })
            .slice(0, 6)
        : [];
    const profiles = Array.isArray(a.profiles) ? a.profiles.map(profile => ({
      id: profile.id,
      label: profile.label,
      feeds: profile.feeds.map(feed => ({ ...feed })),
    })) : [];
    const profile = profiles.find(profile => profile.id === a.profile);
    return {
      news: {
        profile: profile?.id || "",
        profiles,
        feeds: profile?.feeds || [],
        keywords: String(a.keywords || ""),
        stopwords: String(a.stopwords || ""),
        interval_min: Number(a.interval_min) || 48,
      },
      weather: {
        city: String(s.city || ""),
        lat: null == s.lat ? "" : Number(s.lat),
        lon: null == s.lon ? "" : Number(s.lon),
        units: "imperial" === s.units ? "imperial" : "metric",
        interval_min: Number(s.interval_min) || 30,
      },
      fx: {
        base: /^[A-Z]{3}$/.test(String(n.base || "").toUpperCase())
          ? String(n.base).toUpperCase()
          : "USD",
        pairs: o,
        interval_min: Number(n.interval_min) || 60,
      },
      ticker: {
        enabled: !1 !== i.enabled,
        speed: i.speed ?? 65,
        first_speed: i.first_speed ?? 130,
        passes: i.passes ?? 2,
        gap_s: i.gap_s ?? 0,
      },
    };
  }
  function Ce() {
    ((w.content.draft = Ae(w.content.config)),
      (w.content.dirty = !1),
      (w.content.saving = !1));
  }
  async function Le(e) {
    var t = await I("/content", { silent: !1 !== e });
    return (
      (w.content.data = t || {}),
      (w.content.lastFetch = Date.now()),
      ["content", "feeds"].includes(w.route) && Oe(),
      "overview" === w.route && Fe(),
      t
    );
  }
  function _e() {
    (w.content.pollTimer && clearInterval(w.content.pollTimer),
      (w.content.pollTimer = 0));
  }
  function Ee() {
    (_e(),
      s[w.route] &&
        !document.hidden &&
        (w.content.config ||
          I("/content/config", { silent: !0 })
            .then(function (e) {
              ((w.content.config = e || null), "overview" === w.route && Fe());
            })
            .catch(function () {}),
        (!w.content.lastFetch || Date.now() - w.content.lastFetch > 3e3) &&
          Le(!0).catch(function () {}),
        (w.content.pollTimer = setInterval(async function () {
          if (!document.hidden && s[w.route] && !w.content.pollBusy) {
            w.content.pollBusy = !0;
            try {
              await Le(!0);
            } catch (e) {
            } finally {
              w.content.pollBusy = !1;
            }
          }
        }, 5e3))));
  }
  function Pe() {
    var e = w.content.data || {},
      t = e.news || {},
      a = e.weather || {},
      s = e.fx || {},
      n = (w.content.config || {}).ticker || {},
      i = Array.isArray(t.items) ? t.items : [],
      r = Array.isArray(s.rates) ? s.rates : [],
      o = a.valid
        ? Se(a.temp) + Te(a.units) + " · " + (a.city || "—")
        : l10n.text("No data yet"),
      c = s.valid && r[0] ? r[0].pair + " " + formatRate(r[0].rate) : l10n.text("No data yet");
    return (
      l10n.markup('<div class="snapshot-head"><b>Content</b><a href="#/content">Manage →</a></div><div class="snapshot-row"><span>News</span><span>') +
      (i.length ? i.length + " headlines" : l10n.text("No data")) +
      l10n.markup('</span></div><div class="snapshot-row"><span>Weather</span><span>') +
      k(o) +
      l10n.markup('</span></div><div class="snapshot-row"><span>Rates</span><span>') +
      k(c) +
      '</span></div><div class="snapshot-row"><span>Ticker</span><span>' +
      (!1 === n.enabled ? l10n.text("Off") : "On · " + (n.speed || 40) + " px/s") +
      "</span></div>"
    );
  }
  function Fe() {
    var e = g("#ov-content-snapshot");
    e && (e.innerHTML = Pe());
  }
  function Me(e) {
    e = e || {};
    var t = Array.isArray(e.items) ? e.items.slice(0, 8) : [],
      a =
        l10n.markup('<div class="content-live-head"><span>Current headlines</span><span>') +
        k(ze(e.updated)) +
        "</span></div>" +
        (e.error ? '<div class="content-error">' + k(e.error) + "</div>" : "");
    return t.length
      ? a +
          '<div class="news-list">' +
          t
            .map(function (e) {
              return (
                '<div class="news-item"><span class="news-source">' +
                k((e = e || {}).source || "feed") +
                '</span><span class="news-title">' +
                k(e.title || "Untitled item") +
                "</span></div>"
              );
            })
            .join("") +
          "</div>"
      : a +
          l10n.markup('<div class="content-empty">No headlines cached yet. Refresh news to fetch the feeds.</div>');
  }
  function Re(e) {
    if (!(e = e || {}).valid)
      return l10n.markup('<div class="content-live-head"><span>Current conditions</span><span>No data</span></div><div class="content-empty">No weather cached yet. Refresh weather to fetch the forecast.</div>');
    var t = Te(e.units),
      a = Array.isArray(e.daily) ? e.daily.slice(0, 3) : [],
      s = a.length
        ? '<div class="forecast-list">' +
          a
            .map(function (e) {
              return (
                '<div class="forecast-row"><span class="forecast-day">' +
                k(
                  (function (e) {
                    if (!e) return "—";
                    var t = String(e).split("-").map(Number);
                    if (t.length < 3) return String(e);
                    try {
                      return new Intl.DateTimeFormat("en-GB", {
                        weekday: "short",
                        day: "numeric",
                        month: "short",
                        timeZone: "UTC",
                      }).format(new Date(Date.UTC(t[0], t[1] - 1, t[2], 12)));
                    } catch (t) {
                      return String(e);
                    }
                  })((e = e || {}).date),
                ) +
                '</span><span class="forecast-cond">' +
                k(Ne(e.code)) +
                '</span><span class="forecast-temp"><b>' +
                k(Se(e.tmax)) +
                t +
                "</b> / " +
                k(Se(e.tmin)) +
                t +
                "</span></div>"
              );
            })
            .join("") +
          "</div>"
        : "";
    return (
      l10n.markup('<div class="content-live-head"><span>Current conditions</span><span>') +
      k(ze(e.updated)) +
      '</span></div><div class="weather-now"><div class="weather-main"><div class="weather-temp">' +
      k(Se(e.temp)) +
      "<small>" +
      t +
      '</small></div><div class="weather-place">' +
      k(e.city || "—") +
      " · " +
      k(Ne(e.code)) +
      l10n.markup('</div></div><div class="weather-facts"><span>Feels ') +
      k(Se(e.feels)) +
      t +
      l10n.markup("</span><span>Humidity ") +
      k(Se(e.humidity, 0)) +
      l10n.markup("%</span><span>Wind ") +
      k(Se(e.wind_kmh)) +
      " km/h</span></div></div>" +
      s
    );
  }
  /* One-tap codes. Coins are priced in the base currency on the clock
   * (BTC/USD 94071); fiat reads as 1 base = x quote (USD/RUB 78.42). */
  const QUICK_COINS = ["BTC", "ETH", "SOL", "TON", "XRP", "BNB", "LTC", "TRX", "ADA", "DOT", "XLM"];
  const QUICK_FIAT = ["EUR", "RUB", "GBP", "CNY", "JPY", "CHF", "TRY", "KZT", "UAH", "GEL", "AED"];
  function quickPairs(fx) {
    if (fx.pairs.length >= 6) return "";
    const base = String(fx.base || "").toUpperCase();
    const chips = (codes) =>
      codes
        .filter((code) => code !== base && !fx.pairs.includes(code))
        .map((code) => '<button type="button" class="quick-pair" data-action="content-quick-pair" data-code="' + code + '">+ ' + code + "</button>")
        .join("");
    return (
      '<div class="quick-pairs"><span class="quick-label">' + k(l10n.text("Crypto")) + "</span>" + chips(QUICK_COINS) + "</div>" +
      '<div class="quick-pairs"><span class="quick-label">' + k(l10n.text("Currencies")) + "</span>" + chips(QUICK_FIAT) + "</div>"
    );
  }
  /* Same digits as the clock face shows. */
  function formatRate(v) {
    v = Number(v);
    if (!isFinite(v) || v <= 0) return "—";
    if (v >= 10000) return Math.round(v).toLocaleString("en-US").replace(/,/g, "\u2009");
    if (v >= 1000) return v.toLocaleString("en-US", { minimumFractionDigits: 1, maximumFractionDigits: 1 }).replace(/,/g, "\u2009");
    if (v >= 10) return v.toFixed(2);
    if (v >= 0.01) return v.toFixed(4);
    return Number(v.toPrecision(2)).toString();
  }
  function formatChange(rate, change) {
    rate = Number(rate);
    change = Number(change);
    const previous = rate - change;
    if (!isFinite(change) || !(previous > 0)) return "—";
    const pct = (change / previous) * 100;
    if (Math.abs(pct) < 0.005) return "0.00%";
    return (pct > 0 ? "+" : "") + pct.toFixed(2) + "%";
  }
  function De(e) {
    if (!(e = e || {}).valid)
      return l10n.markup('<div class="content-live-head"><span>Rates</span><span>No data</span></div><div class="content-empty">No rates cached yet. Refresh currencies to fetch them.</div>');
    var t = Array.isArray(e.rates) ? e.rates : [],
      a = t.length
        ? t
            .map(function (e) {
              e = e || {};
              var t = Number(e.change),
                a = t > 0 ? "fx-up" : t < 0 ? "fx-down" : "",
                s = t > 0 ? "+" : "";
              return (
                '<div class="fx-row"><span class="fx-pair">' +
                k(e.pair || "—") +
                '</span><span class="fx-rate">' +
                k(formatRate(e.rate)) +
                '</span><span class="fx-change ' +
                a +
                '">' +
                k(formatChange(e.rate, t)) +
                "</span></div>"
              );
            })
            .join("")
        : l10n.markup('<div class="content-empty">No pairs configured. Add a pair to fetch rates.</div>');
    return (
      '<div class="content-live-head"><span>' +
      k(e.base || l10n.text("Rates")) +
      " rates</span><span>" +
      k(ze(e.updated)) +
      '</span></div><div class="fx-list">' +
      a +
      '</div><div class="fx-disclaimer">Not for trading. Rates are cached for the clock display.</div>'
    );
  }
  function Oe() {
    if (["content", "feeds"].includes(w.route)) {
      var e = w.content.data || {},
        t = g("#content-news-live");
      t && (t.innerHTML = Me(e.news));
      var a = g("#content-weather-live");
      a && (a.innerHTML = Re(e.weather));
      var s = g("#content-fx-live");
      s && (s.innerHTML = De(e.fx));
      var n = !!e.busy;
      y("[data-content-refresh]").forEach(function (e) {
        e.disabled = n || (e.dataset.what === "news" &&
          w.content.draft?.news.profile !== w.content.config?.news?.profile);
      });
      var i = g("#content-busy");
      i && (i.hidden = !n);
    }
  }
  function He() {
    ((w.content.dirty = !0),
      y(".content-save-state").forEach(function (e) {
        ((e.textContent = l10n.text("Unsaved changes")), e.classList.add("dirty"));
      }));
  }
  async function resolveWeatherCity(weather, saved) {
    const city = String(weather.city).trim();
    if (
      !saved ||
      city.toLowerCase() === String(saved.city).toLowerCase() ||
      Number(weather.lat) !== Number(saved.lat) ||
      Number(weather.lon) !== Number(saved.lon)
    )
      return;

    const query = new URLSearchParams({
      name: city,
      count: "5",
      language: /\p{Script=Cyrillic}/u.test(city)
        ? "ru"
        : (w.status?.lang || "en").split("-")[0],
    });
    try {
      const response = await fetch(
        "https://geocoding-api.open-meteo.com/v1/search?" + query,
        {
          signal: AbortSignal.timeout(7000),
        },
      );
      if (!response.ok) throw new Error("Geocoding request failed");
      const { results = [] } = await response.json();
      const place =
        results.find(
          (item) => item.name.toLowerCase() === city.toLowerCase(),
        ) || results[0];
      if (
        !place ||
        !Number.isFinite(place.latitude) ||
        !Number.isFinite(place.longitude)
      ) {
        throw new Error(l10n.text("No matching place"));
      }
      weather.lat = place.latitude;
      weather.lon = place.longitude;
    } catch (error) {
      U(
        l10n.text("Could not find coordinates for “") +
          city +
          "”. Check the city or enter both coordinates.",
        "error",
      );
      throw error;
    }
  }

  async function Be() {
    if (!w.content.saving && w.content.draft) {
      /* News, weather and currencies share one Content page and one save. */
      const feedsPage = true;
      var e = (function (e) {
        if (feedsPage) {
          if (!e.news.profile) return l10n.text("Choose a news language.");
          const urls = new Set();
          for (const [index, feed] of e.news.feeds.entries()) {
            const url = feed.url.trim();
            if (!url) continue;
            if (!/^https?:\/\/[^/\s][^\s]*$/.test(url) || url.length > 190)
              return l10n.text("Source ") + (index + 1) + " needs an http(s) URL of up to 190 characters.";
            if (urls.has(url)) return l10n.text("Each source needs a different feed URL.");
            urls.add(url);
          }
          if (String(e.news.keywords || "").length > 96)
            return l10n.text("Keywords must be 96 characters or fewer.");
          if (String(e.news.stopwords || "").length > 96)
            return l10n.text("Stopwords must be 96 characters or fewer.");
          if (
            !Number.isInteger(Number(e.news.interval_min)) ||
            Number(e.news.interval_min) < 5 ||
            Number(e.news.interval_min) > 1440
          )
            return "News interval must be 5–1440 minutes.";
          for (const [field, label, min, max] of tickerControls) {
            const number = Number(e.ticker[field]);
            if (e.ticker[field] === "" || !Number.isInteger(number) || number < min || number > max)
              return label + " must be between " + min + " and " + max + ".";
          }
        }
        if (!String(e.weather.city || "").trim())
          return l10n.text("Weather city cannot be empty.");
        var s = Number(e.weather.lat),
          n = Number(e.weather.lon);
        if (!Number.isFinite(s) || s < -90 || s > 90)
          return "Latitude must be between −90 and 90.";
        if (!Number.isFinite(n) || n < -180 || n > 180)
          return "Longitude must be between −180 and 180.";
        if ("metric" !== e.weather.units && "imperial" !== e.weather.units)
          return "Units must be metric or imperial.";
        if (
          !Number.isInteger(Number(e.weather.interval_min)) ||
          Number(e.weather.interval_min) < 5 ||
          Number(e.weather.interval_min) > 1440
        )
          return "Weather interval must be 5–1440 minutes.";
        var i = String(e.fx.base || "").toUpperCase();
        if (!/^[A-Z]{3}$/.test(i))
          return "Base currency must be three uppercase letters.";
        if (e.fx.pairs.length > 6)
          return l10n.text("At most six currency pairs are allowed.");
        for (var r = {}, o = 0; o < e.fx.pairs.length; o++) {
          var c = String(e.fx.pairs[o] || "").toUpperCase();
          if (!/^[A-Z]{3}$/.test(c))
            return "Currency codes must be three uppercase letters.";
          if (c === i) return "The base currency cannot also be a pair.";
          if (r[c]) return "Duplicate currency pair: " + c + ".";
          r[c] = !0;
        }
        if (
          !Number.isInteger(Number(e.fx.interval_min)) ||
          Number(e.fx.interval_min) < 5 ||
          Number(e.fx.interval_min) > 1440
        )
          return "Currency interval must be 5–1440 minutes.";
        return "";
      })(w.content.draft);
      if (e) U(e, "error");
      else {
        w.content.saving = !0;
        var t,
          a = g('[data-action="content-save"]');
        a &&
          ((a.disabled = !0),
          (a.innerHTML = l10n.markup('<span class="spinner"></span>Saving…')));
        try {
          t = w.content.draft;
          await resolveWeatherCity(t.weather, w.content.config?.weather);
          var s = await I("/content/config", {
            method: "PATCH",
            body: {
              news: {
                profile: t.news.profile,
                feeds: t.news.feeds.map(function (e) {
                  const url = e.url.trim();
                  return { url, enabled: !!url && !!e.enabled };
                }),
                keywords: String(t.news.keywords || "").trim(),
                stopwords: String(t.news.stopwords || "").trim(),
                interval_min: Number(t.news.interval_min),
              },
              ticker: {
                enabled: !!t.ticker.enabled,
                speed: Number(t.ticker.speed),
                first_speed: Number(t.ticker.first_speed),
                passes: Number(t.ticker.passes),
                gap_s: Number(t.ticker.gap_s),
              },
              weather: {
                city: String(t.weather.city).trim(),
                lat: Number(t.weather.lat),
                lon: Number(t.weather.lon),
                units: t.weather.units,
                interval_min: Number(t.weather.interval_min),
              },
              fx: {
                base: String(t.fx.base).toUpperCase(),
                pairs: t.fx.pairs.map(function (e) {
                  return String(e).toUpperCase();
                }),
                interval_min: Number(t.fx.interval_min),
              },
            },
          });
          ((w.content.config = s),
            (w.content.draft = Ae(s)),
            (w.content.dirty = !1),
            (w.content.saving = !1),
            U(feedsPage ? l10n.text("Feed settings saved to the clock") : l10n.text("Content settings saved to the clock"), "success"),
            ce());
        } catch (e) {
          ((w.content.saving = !1),
            a &&
              a.isConnected &&
              ((a.disabled = !1), (a.textContent = feedsPage ? l10n.text("Save feed settings") : l10n.text("Save content settings"))));
        }
      }
    }
  }
  async function Ue(e) {
    if (e)
      if (w.content.data && w.content.data.busy)
        U("A content refresh is already running.", "info");
      else {
        var t;
        try {
          (await I("/content/refresh", { method: "POST", body: { what: e } }),
            U(
              ({
                all: l10n.text("All content"),
                news: l10n.text("News"),
                weather: l10n.text("Weather"),
                fx: l10n.text("Currency rates"),
              }[e] || l10n.text("Content")) + " refresh started",
              "success",
              2200,
            ),
            w.content.data && (w.content.data.busy = !0),
            Oe(),
            await ((t = 140),
            new Promise(function (e) {
              setTimeout(e, t);
            })),
            Le(!0).catch(function () {}),
            [1100, 2200, 3800].forEach(function (e) {
              setTimeout(function () {
                s[w.route] && Le(!0).catch(function () {});
              }, e);
            }));
        } catch (e) {}
      }
  }
  function We(e) {
    var t = w.content.draft;
    if (t) {
      var a = e.getAttribute("data-content-field").split(".");
      if (2 === a.length && t[a[0]]) {
        var s = e.value;
        (e.hasAttribute("data-uppercase") &&
          ((s = String(s)
            .toUpperCase()
            .replace(/[^A-Z]/g, "")
            .slice(0, 3)),
          (e.value = s)),
          (t[a[0]][a[1]] = s),
          He());
      }
    }
  }

  function tgStateLabel(e) {
    if (!e) return l10n.text("Loading…");
    if (e.connected) return l10n.text("Connected");
    if (!e.enabled) return l10n.text("Off");
    if (!e.token_set) return l10n.text("No token");
    return l10n.text("Connecting…");
  }

  /* Live part of the Telegram page: updates the text nodes without touching
   * the inputs, so typing a token is never interrupted by the poll. */
  function tgTick() {
    var t = w.telegram;
    if (!t) return;
    var s = g("#tg-state");
    if (s) {
      s.textContent = tgStateLabel(t);
      s.className = "wifi-state " + (t.connected ? "connected" : "off");
    }
    var bot = g("#tg-bot");
    if (bot) bot.textContent = t.bot ? "@" + t.bot : "—";
    var err = g("#tg-error");
    if (err) {
      err.hidden = !t.error;
      var et = g("#tg-error-text");
      if (et) et.textContent = t.error || "";
    }
    var vol = g("#tg-volume");
    var volVal = g("#tg-volume-val");
    if (vol && volVal) {
      vol.addEventListener("input", function () {
        volVal.textContent = vol.value + "%";
      });
    }
    var unread = g("#tg-unread");
    if (unread) unread.textContent = String(t.unread || 0);
    var last = g("#tg-last");
    if (last) {
      last.textContent =
        t.last && t.last.text
          ? t.last.sender + ": " + t.last.text
          : l10n.text("No messages yet");
    }
    var ign = g("#tg-ignored");
    var it = g("#tg-ignored-text");
    if (ign && it) {
      var chat = t.ignored && t.ignored.chat;
      ign.hidden = !chat;
      if (chat) {
        it.innerHTML =
          l10n.text("Message from ") +
          k(t.ignored.sender || "unknown") +
          " (chat " +
          k(String(chat)) +
          ") was ignored. Add this chat id to allowed users. " +
          l10n.markup('<button class="btn sm" type="button" data-action="tg-add-ignored">Add</button>');
      }
    }
  }

  async function tgPoll() {
    if (document.hidden || w.route !== "telegram") return;
    try {
      w.telegram = await I("/telegram", { silent: !0 });
      tgTick();
    } catch (e) {}
  }

  async function tgLoad(rerender) {
    try {
      w.telegram = await I("/telegram", { silent: !0 });
      w.telegramError = null;
    } catch (e) {
      w.telegramError = e.message || l10n.text("Telegram status unavailable");
    }
    if (rerender) ce();
    else tgTick();
  }

  const telegramTextSizes = [23, 36, 48, 64];

  function tgPage() {
    var t = w.telegram;
    if (!t) {
      return w.telegramError
        ? l10n.markup('<div class="alert"><span class="alert-body"><span class="alert-code">Telegram unavailable</span>') +
            k(w.telegramError) +
            l10n.markup(' <button class="btn sm" type="button" data-action="telegram-test" style="margin-left:8px">Retry</button></span></div>')
        : l10n.markup('<div class="loading" style="min-height:260px"><span class="spinner"></span>Loading bot settings…</div>');
    }
    var head = le(
      l10n.text("Android / Telegram"),
      l10n.text("Telegram"),
      l10n.text("Messages sent to your bot play right on the clock screen. The clock polls Telegram itself — no server and no public IP."),
      l10n.markup('<button class="btn ghost" type="button" data-action="telegram-test">Test connection</button><button class="btn primary" type="button" data-action="telegram-save">Save bot settings</button>'),
    );
    var link =
      l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Bot link</span><span id="tg-state" class="wifi-state ') +
      (t.connected ? "connected" : "off") +
      '">' +
      k(tgStateLabel(t)) +
      '</span></div><div class="panel-body">' +
      l10n.markup('<div class="stat-line"><span class="lbl">Bot</span><span class="val" id="tg-bot">') +
      k(t.bot ? "@" + t.bot : "—") +
      '</span></div>' +
      l10n.markup('<div class="stat-line"><span class="lbl">Token</span><span class="val">') +
      (t.token_set ? l10n.text("Saved ") + k(t.token_hint || "") : l10n.text("Not set")) +
      '</span></div>' +
      l10n.markup('<div class="stat-line"><span class="lbl">Allowed</span><span class="val">') +
      (t.allow ? k(t.allow) : l10n.text("None — messages ignored")) +
      '</span></div>' +
      l10n.markup('<div class="stat-line"><span class="lbl">Unread</span><span class="val" id="tg-unread">') +
      k(String(t.unread || 0)) +
      l10n.markup('</span></div><div class="stat-line"><span class="lbl">Last message</span><span class="val" id="tg-last">') +
      (t.last && t.last.text ? k(t.last.sender + ": " + t.last.text) : l10n.text("No messages yet")) +
      '</span></div>' +
      '<div class="alert" id="tg-error" style="margin-top:14px"' +
      (t.error ? "" : " hidden") +
      l10n.markup('><span class="alert-body"><span class="alert-code">Bot status</span><span id="tg-error-text">') +
      k(t.error || "") +
      '</span></span></div>' +
      '<div class="alert" id="tg-ignored" style="margin-top:14px"' +
      (t.ignored && t.ignored.chat ? "" : " hidden") +
      l10n.markup('><span class="alert-body"><span class="alert-code">Ignored message</span><span id="tg-ignored-text"></span></span></div>') +
      "</div></section>";
    var allowEntries = (t.allow || "")
      .split(",")
      .map(function (name) {
        return name.trim();
      })
      .filter(Boolean)
      .slice(0, 10);
    var allowChips = allowEntries
      .map(function (name) {
        return (
          '<span class="pair-chip" data-user="' +
          k(name) +
          '">' +
          k(name) +
          l10n.markup('<button type="button" data-action="tg-allow-remove" aria-label="Remove">×</button></span>')
        );
      })
      .join("");
    var form =
      l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Bot settings</span><span class="panel-meta">From @BotFather</span></div><div class="panel-body">') +
      l10n.markup('<div class="field"><label for="tg-token">Bot token</label><input class="input" id="tg-token" type="password" autocomplete="off" spellcheck="false" placeholder="') +
      (t.token_set ? l10n.text("Saved — paste a new token to replace it") : "123456789:AA…") +
      l10n.markup('"><div class="hint">Stored in the clock’s NVS and never shown again. Leave empty to keep the saved token.</div>') +
      (t.token_set
        ? l10n.markup('<div style="margin-top:8px"><button class="btn sm danger" type="button" data-action="telegram-token-clear">Clear saved token</button></div>')
        : "") +
      l10n.markup('</div><div class="field"><label>Allowed users</label><div class="pair-list" id="tg-allow-chips">') +
      (allowChips || l10n.markup('<span class="hint">No users yet — every message is ignored.</span>')) +
      l10n.markup('</div><div class="inline-add"><input class="input" id="tg-allow-input" placeholder="@username or chat id" maxlength="40" autocomplete="off" spellcheck="false"><button class="btn sm" type="button" data-action="tg-allow-add">Add</button></div><div class="hint">Up to 10 users. An empty list ignores every message. Use @username or the numeric chat id.</div></div>') +
      l10n.markup('<div class="switch-row"><div class="row-copy"><div class="row-title">Bot enabled</div><div class="row-sub">Poll Telegram while the clock is online</div></div><label class="switch"><input type="checkbox" id="tg-enabled" ') +
      (t.enabled ? "checked" : "") +
      l10n.markup(' aria-label="Bot enabled"><span class="track"></span></label></div>') +
      "</div></section>";
    var hours = "";
    for (var h = 0; h < 24; h++) {
      var hs = (h < 10 ? "0" : "") + h;
      hours += '<option value="' + h + '"' + (h === (t.quiet_start || 0) ? " selected" : "") + ">" + hs + ":00</option>";
    }
    var hoursEnd = "";
    for (var h2 = 0; h2 < 24; h2++) {
      var he = (h2 < 10 ? "0" : "") + h2;
      hoursEnd += '<option value="' + h2 + '"' + (h2 === (t.quiet_end || 0) ? " selected" : "") + ">" + he + ":00</option>";
    }
    var melodies = [l10n.text("Telegram"), l10n.text("Gentle"), l10n.text("Ping")];
    var melodyOptions = melodies
      .map(function (name, id) {
        return '<option value="' + id + '"' + (id === (t.melody || 0) ? " selected" : "") + ">" + name + "</option>";
      })
      .join("");
    var quietOn = (t.quiet_start || 0) !== (t.quiet_end || 0);
    var volume = t.volume == null ? 60 : t.volume;
    const passes = t.passes ?? 1;
    const speed = t.speed_pct ?? 100;
    const passOptions = [1, 2, 3, 4, 5].map(count =>
      `<option value="${count}" ${count === passes ? "selected" : ""}>${count}</option>`
    ).join("");
    const playback = `<section class="panel">
      <div class="panel-head"><span class="panel-title">${l10n.text("Message playback")}</span></div>
      <div class="panel-body">
        <div class="field"><label for="tg-passes">${l10n.text("Passes per message")}</label>
          <select class="input" id="tg-passes">${passOptions}</select>
        </div>
        <div class="field"><label for="tg-speed">${l10n.text("Scroll speed")} <output id="tg-speed-value" for="tg-speed">${speed}%</output></label>
          <input class="range" id="tg-speed" type="range" min="50" max="200" step="1" value="${speed}"
                 aria-describedby="tg-speed-hint">
          <div class="hint" id="tg-speed-hint">${l10n.text("100% is the standard fast pace. Save before playing a test message.")}</div>
        </div>
      </div>
    </section>`;
    const textSizeIndex = telegramTextSizes.indexOf(t.text_px);
    const textSize = textSizeIndex < 0 ? telegramTextSizes.indexOf(48) : textSizeIndex;
    var style =
      l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Message style</span><span class="panel-meta">On the clock</span></div><div class="panel-body">') +
      l10n.markup('<div class="grid-2"><div class="field"><label for="tg-bg">Background</label><input class="input" id="tg-bg" type="color" value="') +
      k(t.bg || "#1E9BD7") +
      l10n.markup('"></div><div class="field"><label for="tg-fg">Text</label><input class="input" id="tg-fg" type="color" value="') +
      k(t.fg || "#FFFFFF") +
      `"></div></div>
      <div class="field">
        <label for="tg-text-size">${l10n.text("Text size")} <output id="tg-text-size-value" for="tg-text-size">${telegramTextSizes[textSize]} px</output></label>
        <input class="range" id="tg-text-size" type="range" min="0" max="${telegramTextSizes.length - 1}" step="1"
               value="${textSize}" aria-valuetext="${telegramTextSizes[textSize]} pixels">
      </div></div></section>`;
    var sound =
      l10n.markup('<section class="panel"><div class="panel-head"><span class="panel-title">Notification sound</span><span class="panel-meta">Clock speaker</span></div><div class="panel-body">') +
      l10n.markup('<div class="switch-row"><div class="row-copy"><div class="row-title">Play a sound</div><div class="row-sub">A short melody when a message arrives</div></div><label class="switch"><input type="checkbox" id="tg-sound" ') +
      (t.sound ? "checked" : "") +
      l10n.markup(' aria-label="Play a sound"><span class="track"></span></label></div>') +
      l10n.markup('<div class="field"><label for="tg-melody">Melody</label><div class="inline-add"><select class="input" id="tg-melody">') +
      melodyOptions +
      l10n.markup('</select><button class="btn ghost" type="button" data-action="telegram-sound">Test sound</button></div></div>') +
      l10n.markup('<div class="field"><label for="tg-volume">Volume <span id="tg-volume-val">') +
      volume +
      '%</span></label><input class="range" id="tg-volume" type="range" min="0" max="100" step="5" value="' +
      volume +
      '"></div>' +
      l10n.markup('<div class="switch-row"><div class="row-copy"><div class="row-title">Quiet hours</div><div class="row-sub">Mute the message sound in this window</div></div><label class="switch"><input type="checkbox" id="tg-quiet-on" ') +
      (quietOn ? "checked" : "") +
      l10n.markup(' aria-label="Quiet hours"><span class="track"></span></label></div>') +
      l10n.markup('<div class="grid-2"><div class="field"><label for="tg-quiet-start">From</label><select class="input" id="tg-quiet-start">') +
      hours +
      l10n.markup('</select></div><div class="field"><label for="tg-quiet-end">To</label><select class="input" id="tg-quiet-end">') +
      hoursEnd +
      "</select></div></div></div></section>";
    var aside =
      l10n.markup('<aside class="split-aside"><section class="panel"><div class="panel-head"><span class="panel-title">Preview</span><span class="panel-meta">240 × 135</span></div><div class="panel-body"><p class="hint" style="margin:0 0 12px">Incoming messages play on the clock: the sender appears in the top line, the text scrolls across a colored band and the bottom line shows the time. The clock keeps the last 10 messages; the front button replays them, a 3-second hold clears them.</p><button class="btn" type="button" data-action="telegram-show">Show test message on the clock</button></div></section>') +
      l10n.markup('<div class="preview-aside-note"><b>How to connect</b><br>1. Open @BotFather, send /newbot and copy the token.<br>2. Paste the token here and save.<br>3. Write to your bot and add your @username (or chat id) to the allowed list.</div>') +
      l10n.markup('<div class="preview-aside-note"><b>Privacy.</b> The bot only shows messages from allowed users. Anyone else is ignored, and the page tells you which chat to add.</div></aside>');
    return (
      head +
      '<div class="page-split tg-page"><div class="stack">' +
      link +
      playback +
      form +
      style +
      sound +
      "</div>" +
      aside +
      "</div>"
    );
  }

  async function je(e) {
    var t = e.target.closest("[data-action]");
    if (t && !t.disabled)
      switch (t.getAttribute("data-action")) {
        case "telegram-save":
          await (async function () {
            var button = g('[data-action="telegram-save"]'),
              token = (g("#tg-token").value || "").trim(),
              allow = Array.prototype.map
                .call(document.querySelectorAll("#tg-allow-chips .pair-chip"), function (chip) {
                  return chip.getAttribute("data-user") || "";
                })
                .filter(Boolean)
                .join(", "),
              enabled = !!g("#tg-enabled").checked,
              quietOn = !!g("#tg-quiet-on").checked,
              body = {
                allow: allow,
                enabled: enabled,
                bg: g("#tg-bg").value,
                fg: g("#tg-fg").value,
                text_px: telegramTextSizes[Number(g("#tg-text-size").value)],
                sound: !!g("#tg-sound").checked,
                melody: Number(g("#tg-melody").value),
                volume: Number(g("#tg-volume").value),
                passes: Number(g("#tg-passes").value),
                speed_pct: Number(g("#tg-speed").value),
                quiet_start: quietOn ? Number(g("#tg-quiet-start").value) : 0,
                quiet_end: quietOn ? Number(g("#tg-quiet-end").value) : 0,
              };
            if (token) body.token = token;
            if (button) {
              button.disabled = !0;
              button.innerHTML = l10n.markup('<span class="spinner"></span>Saving…');
            }
            try {
              w.telegram = await I("/telegram", {
                method: "PATCH",
                body: body,
              });
              U(l10n.text("Bot settings saved"), "success", 2400);
              ce();
            } catch (e) {
              if (button) {
                button.disabled = !1;
                button.textContent = l10n.text("Save bot settings");
              }
              U(e.message || l10n.text("Could not save the bot settings"), "error");
            }
          })();
          break;
        case "telegram-test":
          try {
            await I("/telegram/test", { method: "POST" });
            U(l10n.text("Checking the bot…"), "success", 2e3);
            setTimeout(function () {
              tgPoll();
            }, 2500);
          } catch (e) {}
          break;
        case "telegram-token-clear":
          await (async function () {
            if (
              !(await ge({
                title: l10n.text("Clear the saved bot token?"),
                message:
                  "The clock stops polling Telegram until you paste a new token. The old token is removed from the device.",
                confirmLabel: l10n.text("Clear token"),
                danger: !0,
              }))
            )
              return;
            try {
              await I("/telegram", { method: "PATCH", body: { clear_token: !0 } });
              U(l10n.text("Bot token cleared"), "success", 2400);
              await tgLoad(!0);
            } catch (e) {
              U(e.message || "Could not clear the token", "error");
            }
          })();
          break;
        case "tg-allow-add":
          (function () {
            var input = g("#tg-allow-input"),
              list = g("#tg-allow-chips");
            if (!input || !list) return;
            var name = (input.value || "").trim().replace(/,/g, " ");
            if (!name) return;
            var current = Array.prototype.map
              .call(list.querySelectorAll(".pair-chip"), function (chip) {
                return chip.getAttribute("data-user") || "";
              })
              .filter(Boolean);
            var bare = name.replace(/^@/, "").toLowerCase();
            var exists = current.some(function (item) {
              return item.replace(/^@/, "").toLowerCase() === bare;
            });
            if (exists) {
              U("That user is already in the list", "error");
              return;
            }
            if (current.length >= 10) {
              U("Up to 10 allowed users", "error");
              return;
            }
            if (list.querySelector(".hint")) list.innerHTML = "";
            var chip = document.createElement("span");
            chip.className = "pair-chip";
            chip.setAttribute("data-user", name);
            chip.innerHTML =
              k(name) +
              l10n.markup('<button type="button" data-action="tg-allow-remove" aria-label="Remove">×</button>');
            list.appendChild(chip);
            input.value = "";
            input.focus();
          })();
          break;
        case "tg-allow-remove": {
          var chip = t.closest(".pair-chip");
          if (chip) {
            var list = chip.parentNode;
            chip.remove();
            if (list && !list.querySelector(".pair-chip")) {
              list.innerHTML = l10n.markup('<span class="hint">No users yet — every message is ignored.</span>');
            }
          }
          break;
        }
        case "telegram-sound":
          await (async function () {
            var melody = g("#tg-melody"),
              volume = g("#tg-volume");
            if (!melody || !volume) return;
            try {
              await I("/telegram", {
                method: "PATCH",
                body: {
                  melody: Number(melody.value),
                  volume: Number(volume.value),
                },
              });
              await I("/telegram/sound", { method: "POST" });
              U("Playing the melody at " + volume.value + "%", "success", 1800);
            } catch (e) {
              U(e.message || l10n.text("Could not play the sound"), "error");
            }
          })();
          break;
        case "telegram-show":
          try {
            await I("/telegram/message", {
              method: "POST",
              body: {
                sender: l10n.text("Telegram"),
                text: l10n.text("Test message from the web page. Incoming messages look like this on the clock."),
              },
            });
            U(l10n.text("Test message shown on the clock"), "success", 2600);
          } catch (e) {}
          break;
        case "tg-add-ignored": {
          var allowInput = g("#tg-allow");
          if (allowInput && w.telegram && w.telegram.ignored && w.telegram.ignored.chat) {
            var chat = String(w.telegram.ignored.chat);
            allowInput.value = allowInput.value
              ? allowInput.value.replace(/[\s,]+$/, "") + ", " + chat
              : chat;
          }
          break;
        }
        case "preview-refresh":
          J();
          break;
        case "overview-refresh":
          try {
            (await K(!0),
              w.version || (await Q()),
              ce(),
              U("Status refreshed", "success", 2e3));
          } catch (e) {}
          break;
        case "system-refresh":
          try {
            (await Q(),
              await K(!0),
              ce(),
              U(l10n.text("System information refreshed"), "success", 2200));
          } catch (e) {}
          break;
        case "change-password":
          authChangePassword();
          break;
        case "sign-out":
          authSignOut();
          break;
        case "reboot":
          await (async function () {
            if (
              await ge({
                title: l10n.text("Reboot the clock?"),
                message:
                  "The clock restarts and its web interface disappears for a few seconds. Alarms and settings are kept.",
                confirmLabel: l10n.text("Reboot"),
              })
            )
              try {
                (await I("/reboot", { method: "POST" }),
                  U(
                    l10n.text("Reboot requested — the clock will return in a few seconds."),
                    "success",
                    6e3,
                  ),
                  setTimeout(function () {
                    location.reload();
                  }, 5e3));
              } catch (e) {}
          })();
          break;
        case "factory-reset":
          await (async function () {
            if (
              await ge({
                title: l10n.text("Factory reset?"),
                message:
                  l10n.text("All settings, Wi-Fi credentials and alarms will be erased. The clock returns to AP setup mode with a new password."),
                confirmLabel: l10n.text("Erase and reset"),
                danger: !0,
              })
            )
              try {
                (await I("/factory_reset", { method: "POST" }),
                  U(
                    "Factory reset started. Reconnect to the clock’s access point.",
                    "success",
                    8e3,
                  ),
                  (w.wiz = null),
                  setTimeout(function () {
                    ((location.hash = "#/setup"), location.reload());
                  }, 3500));
              } catch (e) {}
          })();
          break;
        case "clock-save":
          await (async function () {
            if (!w.clock.saving && w.clock.draft) {
              (clearTimeout(w.clock.brightnessTimer), (w.clock.saving = !0));
              var e = g('[data-action="clock-save"]');
              e &&
                ((e.disabled = !0),
                (e.innerHTML = l10n.markup('<span class="spinner"></span>Saving…')));
              var t = w.clock.draft,
                a = {
                  clock_format: t.clock_format,
                  clock_font: Number(t.clock_font) || 0,
                  show_seconds: !!t.show_seconds,
                  show_date: !!t.show_date,
                  chime_enabled: !!t.chime_enabled,
                  brightness: t.brightness,
                  theme: t.theme,
                };
              try {
                var s = await I("/config", { method: "PATCH", body: a });
                ((w.config = s),
                  (w.clock.draft = {
                    clock_format: 12 === Number(s.clock_format) ? 12 : 24,
                    clock_font: Number(s.clock_font) || 0,
                    show_seconds: !!s.show_seconds,
                    show_date: !1 !== s.show_date,
                    chime_enabled: !1 !== s.chime_enabled,
                    chime_volume: null == s.chime_volume ? t.chime_volume : s.chime_volume,
                    brightness:
                      null == s.brightness ? t.brightness : s.brightness,
                    theme: c[s.theme] ? s.theme : t.theme,
                  }),
                  (w.clock.dirty = !1),
                  B(w.clock.draft.theme),
                  U(l10n.text("Clock settings saved to the device"), "success"),
                  ue());
              } catch (e) {
                ((w.clock.saving = !1),
                  (w.clock.draft = null),
                  (w.clock.dirty = !1),
                  w.config && B(w.config.theme),
                  "clock" === w.route ? ce() : ue());
              } finally {
                ((w.clock.saving = !1),
                  e &&
                    e.isConnected &&
                    ((e.disabled = !1), (e.textContent = l10n.text("Save to clock"))),
                  ue());
              }
            }
          })();
          break;
        case "clock-reset":
          ((w.clock.draft = null),
            (w.clock.dirty = !1),
            w.config && B(w.config.theme),
            te(),
            ce());
          break;
        case "clock-font":
          const font = Number(t.dataset.font);
          if (
            w.clock.draft &&
            Number.isInteger(font) &&
            font >= 0 &&
            font < clockFonts.length
          ) {
            w.clock.draft.clock_font = font;
            document
              .querySelectorAll('[data-action="clock-font"]')
              .forEach((button) => {
                const selected = Number(button.dataset.font) === font;
                button.classList.toggle("on", selected);
                button.setAttribute("aria-pressed", String(selected));
              });
            de();
          }
          break;
        case "clock-format":
          var a = Number(t.getAttribute("data-value"));
          !w.clock.draft ||
            (12 !== a && 24 !== a) ||
            ((w.clock.draft.clock_format = a), de(), ce());
          break;
        case "clock-theme": {
          const theme = t.dataset.theme;
          if (w.clock.draft && Object.hasOwn(c, theme) && w.clock.draft.theme !== theme) {
            w.clock.draft.theme = theme;
            B(theme);
            g("#clock-theme-name").textContent = c[theme].label;
            y('[data-action="clock-theme"]').forEach(function (button) {
              const selected = button.dataset.theme === theme;
              button.classList.toggle("on", selected);
              button.setAttribute("aria-pressed", String(selected));
            });
            de();
          }
          break;
        }
        case "chime-test":
          try {
            (await I("/chime/test", { method: "POST" }),
              U(l10n.text("Six pips are playing on the clock"), "success", 2600));
          } catch (e) {}
          break;
        case "content-save":
          await Be();
          break;
        case "content-refresh":
          await Ue(t.getAttribute("data-what"));
          break;
        case "feed-restore": {
          const feed = w.content.draft?.news.feeds[Number(t.dataset.index)];
          if (feed?.preset_url) {
            feed.url = feed.preset_url;
            feed.enabled = true;
            He();
            ce();
          }
          break;
        }
        case "content-quick-pair": {
          const draft = w.content.draft;
          const code = t.getAttribute("data-code");
          if (!draft || !code) break;
          if (draft.fx.pairs.length >= 6) {
            U(l10n.text("Six currency pairs is the maximum."), "error");
            break;
          }
          if (code === String(draft.fx.base).toUpperCase() || draft.fx.pairs.includes(code)) break;
          draft.fx.pairs.push(code);
          He();
          ce();
          break;
        }
        case "content-remove-pair":
          w.content.draft &&
            (w.content.draft.fx.pairs.splice(
              Number(t.getAttribute("data-index")),
              1,
            ),
            He(),
            ce());
          break;
        case "alarm-add":
          he(null);
          break;
        case "alarm-edit":
          var n = Number(t.getAttribute("data-id")),
            i = w.alarms.find(function (e) {
              return Number(e.id) === n;
            });
          i && he(i);
          break;
        case "alarm-del":
          await (async function (e) {
            var t = w.alarms.find(function (t) {
              return Number(t.id) === e;
            });
            if (
              t &&
              (await ge({
                title: l10n.text("Delete alarm?"),
                message:
                  "“" +
                  (t.label || l10n.text("Alarm")) +
                  "” at " +
                  x(t.hour) +
                  ":" +
                  x(t.minute) +
                  " will be removed from the clock. This cannot be undone.",
                confirmLabel: l10n.text("Delete"),
                danger: !0,
              }))
            )
              try {
                (await I("/alarms/" + e, { method: "DELETE" }),
                  (w.alarms = w.alarms.filter(function (t) {
                    return Number(t.id) !== e;
                  })),
                  U(l10n.text("Alarm deleted"), "success"),
                  "alarms" === w.route && ce());
              } catch (e) {}
          })(Number(t.getAttribute("data-id")));
          break;
        case "alarm-test":
          await fe(Number(t.getAttribute("data-id")), t);
          break;
        case "alarms-retry":
          (await Y(), "alarms" === w.route && ce());
          break;
        case "wifi-scan":
          await (async function () {
            if (!w.scanBusy) {
              ((w.scanBusy = !0),
                (w.netError = null),
                "network" === w.route && ce());
              try {
                var e = await I("/wifi/scan", { method: "POST", timeout: 9e3 });
                ((w.scan = Array.isArray(e && e.networks) ? e.networks : []),
                  H(),
                  U(
                    l10n.text("Scan complete — ") +
                      w.scan.length +
                      " network" +
                      (1 === w.scan.length ? "" : "s") +
                      " found",
                    "success",
                    2600,
                  ));
              } catch (e) {
                w.netError = {
                  code: e.code || "wifi_scan_failed",
                  message: e.message || "The scan failed.",
                };
              } finally {
                ((w.scanBusy = !1), "network" === w.route && ce());
              }
            }
          })();
          break;
        case "wifi-select":
          ((w.scanSelected = t.getAttribute("data-ssid")),
            (w.netPw = ""),
            (w.netPwVisible = !1),
            (w.netError = null),
            ce(),
            setTimeout(function () {
              var e = g("#wifi-password");
              e && e.focus();
            }, 30));
          break;
        case "wifi-cancel":
          ((w.scanSelected = null), (w.netPw = ""), (w.netError = null), ce());
          break;
        case "wifi-pw-toggle":
          var r = g("#wifi-password");
          r &&
            ((w.netPwVisible = "password" === r.type),
            (r.type = w.netPwVisible ? "text" : "password"),
            (t.textContent = w.netPwVisible ? l10n.text("Hide") : l10n.text("Show")),
            r.focus());
          break;
        case "wifi-disconnect":
          await (async function () {
            try {
              (await I("/wifi/disconnect", { method: "POST" }),
                (w.netError = null),
                U("Wi-Fi disconnected — AP mode is active", "success"));
              try {
                await K(!0);
              } catch (e) {}
              "network" === w.route && ce();
            } catch (e) {
              ((w.netError = {
                code: e.code || "wifi_disconnect_failed",
                message: e.message || l10n.text("Could not disconnect."),
              }),
                "network" === w.route && ce());
            }
          })();
          break;
        case "network-refresh":
          try {
            (await K(!0),
              "network" === w.route && ce(),
              U(l10n.text("Network status refreshed"), "success", 2e3));
          } catch (e) {}
          break;
        case "net-error-dismiss":
          ((w.netError = null), ce());
          break;
        case "save-language": {
          const select = g("#interface-language");
          if (!select || t.disabled) break;
          t.disabled = true;
          try {
            const config = await I("/config", {
              method: "PATCH", body: { lang: select.value }, silent: true,
            });
            w.config = config;
            if (w.status) w.status.lang = config.lang;
            l10n.set(config.lang, true);
            authButton();
            ce();
            U(l10n.text("Language saved"), "success");
          } catch (_) {
            U(l10n.text("Could not save the language."), "error");
          } finally {
            t.disabled = false;
          }
          break;
        }
        case "setup-lang":
          w.wiz &&
            ((w.wiz.lang = t.getAttribute("data-lang")),
            l10n.set(w.wiz.lang),
            authButton(),
            (w.wiz.error = ""),
            ce());
          break;
        case "setup-next":
          be();
          break;
        case "setup-back":
          w.wiz &&
            w.wiz.step > 1 &&
            !w.wiz.connecting &&
            ((w.wiz.step -= 1), (w.wiz.error = ""), ce());
          break;
        case "setup-scan":
          await (async function () {
            var e = w.wiz;
            if (e && !e.scanning) {
              ((e.scanning = !0), (e.error = ""), ce());
              try {
                var t = await I("/wifi/scan", { method: "POST", timeout: 9e3 });
                ((e.scan = Array.isArray(t && t.networks) ? t.networks : []),
                  (w.scan = e.scan.slice()),
                  H(),
                  U(
                    l10n.text("Scan complete — ") +
                      e.scan.length +
                      " network" +
                      (1 === e.scan.length ? "" : "s") +
                      " found",
                    "success",
                    2600,
                  ));
              } catch (t) {
                e.error = t.message || l10n.text("The scan failed. Try again.");
              } finally {
                ((e.scanning = !1), "setup" === w.route && ce());
              }
            }
          })();
          break;
        case "setup-wifi":
          if (w.wiz) {
            var o = t.getAttribute("data-ssid");
            (w.wiz.ssid !== o && (w.wiz.password = ""),
              (w.wiz.ssid = o),
              (w.wiz.error = ""),
              ce(),
              setTimeout(function () {
                var e = g("#setup-wifi-pw");
                e && e.focus();
              }, 30));
          }
          break;
        case "setup-toggle-pw":
          w.wiz && ((w.wiz.showPw = !w.wiz.showPw), ce());
          break;
        case "setup-skip-wifi":
          w.wiz &&
            ((w.wiz.ssid = ""),
            (w.wiz.password = ""),
            (w.wiz.showPw = !1),
            (w.wiz.error = ""),
            (w.wiz.step = 4),
            ce());
      }
  }
  function Ie(e) {
    var t = e.target;
    if (t.matches("[data-alarm-toggle]"))
      !(async function (e, t, a) {
        var s = w.alarms.find(function (t) {
          return Number(t.id) === e;
        });
        if (s) {
          var n = !!s.enabled;
          s.enabled = t;
          var i = a.closest(".alarm-row");
          if (i) {
            i.classList.toggle("off", !t);
            var r = g("[data-alarm-state]", i);
            r &&
              ((r.textContent = t ? l10n.text("On") : l10n.text("Off")),
              r.classList.toggle("accent", t));
          }
          try {
            var o = await I("/alarms/" + e, {
              method: "PATCH",
              body: { enabled: t },
            });
            Object.assign(s, o || {});
          } catch (e) {
            if (((s.enabled = n), (a.checked = n), i)) {
              i.classList.toggle("off", !n);
              var c = g("[data-alarm-state]", i);
              c &&
                ((c.textContent = n ? l10n.text("On") : l10n.text("Off")),
                c.classList.toggle("accent", n));
            }
          }
        }
      })(Number(t.getAttribute("data-alarm-toggle")), t.checked, t);
    else if (t.matches("[data-clock-toggle]")) {
      if (!w.clock.draft) return;
      var a = t.getAttribute("data-clock-toggle");
      ((w.clock.draft[a] = t.checked), de());
    } else if (t.id === "feed-language") {
      const news = w.content.draft?.news;
      const profile = news?.profiles.find(profile => profile.id === t.value);
      if (profile) {
        news.profile = profile.id;
        news.feeds = profile.feeds;
        He();
        ce();
      }
    } else if (t.matches("[data-feed-toggle]") && w.content.draft) {
      w.content.draft.news.feeds[Number(t.dataset.feedToggle)].enabled = t.checked;
      He();
    } else if (t.matches('[data-content-toggle="ticker.enabled"]') && w.content.draft) {
      w.content.draft.ticker.enabled = t.checked;
      He();
    } else if (t.matches("[data-content-field]")) {
      We(t);
    }
  }
  function Ke(e) {
    var t = e.target;
    if (t.matches('[data-clock-range="chime_volume"]')) {
      if (!w.clock.draft) return;
      var v = T(Number(t.value), 0, 100);
      w.clock.draft.chime_volume = v;
      var label = g("#clock-chime-volume-val");
      label && (label.innerHTML = v + "<small>%</small>");
      clearTimeout(w.clock.chimeTimer);
      w.clock.chimeTimer = setTimeout(async function () {
        try {
          var saved = await I("/config", { method: "PATCH", body: { chime_volume: v } });
          saved && (w.config = saved);
        } catch (err) {}
      }, 380);
    } else if (t.matches('[data-clock-range="brightness"]')) {
      if (!w.clock.draft) return;
      var a = T(Number(t.value), 0, 100);
      ((w.clock.draft.brightness = a),
        pe(),
        clearTimeout(w.clock.brightnessTimer),
        (w.clock.brightnessTimer = setTimeout(function () {
          ve(a);
        }, 380)));
    } else if (t.id === "tg-text-size") {
      const size = telegramTextSizes[Number(t.value)];
      g("#tg-text-size-value").value = size + " px";
      t.setAttribute("aria-valuetext", size + " pixels");
    } else if (t.id === "tg-speed") {
      g("#tg-speed-value").value = t.value + "%";
    } else if (t.matches("[data-feed-url]") && w.content.draft) {
      const index = Number(t.dataset.feedUrl);
      const feed = w.content.draft.news.feeds[index];
      if (!feed.url && t.value && !feed.enabled) {
        feed.enabled = true;
        g(`[data-feed-toggle="${index}"]`).checked = true;
      }
      feed.url = t.value;
      He();
    } else if (t.matches("[data-content-field]")) We(t);
  }
  (async function () {
    (!(function () {
      (document.addEventListener("click", je),
        document.addEventListener("change", Ie),
        document.addEventListener("input", Ke),
        document.addEventListener("keydown", function (e) {
          if ("Escape" === e.key) {
            /* The sign-in dialog is a gate, not a dismissible modal. */
            if (g("#auth-backdrop")) return;
            var t = g("#modal-root");
            t && t.children.length && we();
          }
        }));
      var e = g("#retry-btn");
      e && e.addEventListener("click", xe);
      var ab = g("#auth-btn");
      (ab && ab.addEventListener("click", authAction), authButton());
      var t = g("#ring-snooze");
      t && t.addEventListener("click", ye);
      var n = g("#ring-stop");
      (n && n.addEventListener("click", ke),
        document.addEventListener("visibilitychange", function () {
          document.hidden
            ? (X(), _e())
            : (a[w.route] && J(),
              s[w.route] && Ee(),
              !1 === w.statusBusy && K(!0).catch(function () {}));
        }),
        window.addEventListener("online", function () {
          K(!0).catch(function () {});
        }));
    })(),
      B("crimson"));
    /* Every API call needs the admin password: ask for it once before the boot
     * burst so a slow typist does not race the per-request timeouts. */
    l10n.staticPage(document.body);
    authButton();
    await authGate();
    var e,
      n = await Promise.allSettled([
        I("/setup", { silent: !0 }),
        I("/status", { silent: !0 }),
        I("/config", { silent: !0 }),
        I("/languages", { silent: !0 }),
        I("/timezones", { silent: !0 }),
      ]);
    ("fulfilled" === n[0].status && (w.setup = n[0].value || null),
      "fulfilled" === n[1].status && (w.status = n[1].value || null),
      "fulfilled" === n[2].status && (w.config = n[2].value || null),
      "fulfilled" === n[3].status && (w.languages = n[3].value || null),
      "fulfilled" === n[4].status && (w.timezones = n[4].value || null),
      w.config && B(w.config.theme),
      (w.config?.lang || w.status?.lang) &&
        l10n.set(w.config?.lang || w.status?.lang, true),
      authButton(),
      Z());
    var i = /\/setup\/?$/.test(location.pathname),
      r = ae();
    (i
      ? ((e = "setup"), se("setup"))
      : w.setup && w.setup.needed
        ? ((e = "setup"), "setup" !== ae() && se("setup"))
        : t.includes(r)
          ? ((e = r), (location.hash || "") !== "#/" + r && se(r))
          : ((e = "overview"), se("overview")),
      (w.route = e),
      document.body.classList.toggle("is-setup", "setup" === e),
      re());
    var o = g("#view");
    (o && (o.innerHTML = b),
      await ee(e, !1),
      (w.booted = !0),
      ce(),
      clearInterval(w.statusTimer),
      (w.statusTimer = setInterval(async function () {
        if (!document.hidden && !w.statusBusy) {
          w.statusBusy = !0;
          try {
            await K(!0);
          } catch (e) {
          } finally {
            w.statusBusy = !1;
          }
        }
      }, 4e3)),
      window.addEventListener("hashchange", ie));
  })().catch(function (e) {
    var t = g("#view");
    t &&
      (t.innerHTML =
        l10n.markup('<div class="loading">Kukushka could not start. <button class="btn sm" id="boot-retry" type="button">Retry</button></div>'));
    var a = g("#boot-retry");
    (a &&
      a.addEventListener("click", function () {
        location.reload();
      }),
      W());
  });
})();
