// Shared frontend utilities: theme, API helper, route guards, safe DOM helpers

(function initTheme() {
  const saved = localStorage.getItem("theme") || "light";
  document.documentElement.setAttribute("data-theme", saved);
})();

function toggleTheme() {
  const current = document.documentElement.getAttribute("data-theme") || "light";
  const next = current === "dark" ? "light" : "dark";
  document.documentElement.setAttribute("data-theme", next);
  localStorage.setItem("theme", next);
  const btn = document.getElementById("themeBtn");
  if (btn) btn.textContent = next === "dark" ? "Light Mode" : "Dark Mode";
}

function syncThemeButton() {
  const current = document.documentElement.getAttribute("data-theme") || "light";
  const btn = document.getElementById("themeBtn");
  if (btn) btn.textContent = current === "dark" ? "Light Mode" : "Dark Mode";
}

function getToken() {
  return sessionStorage.getItem("token") || "";
}

function clearSession() {
  sessionStorage.removeItem("token");
  sessionStorage.removeItem("role");
  sessionStorage.removeItem("username");
  sessionStorage.removeItem("fullName");
}

async function api(url, options = {}) {
  const headers = Object.assign(
    { "Content-Type": "application/json" },
    options.headers || {}
  );
  const token = getToken();
  if (token) {
    headers["Authorization"] = "Bearer " + token;
  }

  const res = await fetch(url, Object.assign({}, options, { headers }));
  let data = {};
  try {
    data = await res.json();
  } catch (_) {
    data = {};
  }

  if (res.status === 401 && !options.skipAuthRedirect) {
    clearSession();
    window.location.replace("/login.html");
    throw new Error(data.error || "Session expired. Redirecting to login...");
  }

  if (!res.ok) {
    throw new Error(data.error || "Request failed (" + res.status + ")");
  }
  return data;
}

async function logout() {
  try {
    await api("/api/logout", { method: "POST", skipAuthRedirect: true });
  } catch (_) {
    // ignore network errors on logout
  }
  clearSession();
  window.location.replace("/login.html");
}

// Route guard for protected pages (dashboard.html, admin.html)
async function requireAuth(expectedRole) {
  syncThemeButton();
  const token = getToken();
  if (!token) {
    window.location.replace("/login.html");
    return null;
  }
  try {
    const me = await api("/api/me");
    const hasExpectedRole = me.role === expectedRole ||
      (expectedRole === "faculty" && me.role === "admin");
    if (expectedRole && !hasExpectedRole) {
      clearSession();
      window.location.replace("/login.html");
      return null;
    }
    return me;
  } catch (_) {
    clearSession();
    window.location.replace("/login.html");
    return null;
  }
}

// Prevent Back button from showing cached private pages after logout
function setupBackButtonGuard() {
  window.addEventListener("pageshow", function (event) {
    if (event.persisted && !getToken()) {
      window.location.replace("/login.html");
    }
  });
}

function formatDuration(totalSeconds) {
  const sec = Math.max(0, Math.floor(totalSeconds || 0));
  const h = Math.floor(sec / 3600);
  const m = Math.floor((sec % 3600) / 60);
  const s = sec % 60;
  return [h, m, s].map((v) => String(v).padStart(2, "0")).join(":");
}

// Safe DOM creation using textContent (never innerHTML) to prevent XSS
function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
}

function showMessage(containerId, text, type) {
  const box = document.getElementById(containerId);
  if (!box) return;
  if (!text) {
    box.className = "alert hidden";
    box.textContent = "";
    return;
  }
  box.className = "alert alert-" + (type || "error");
  box.textContent = text;
}
