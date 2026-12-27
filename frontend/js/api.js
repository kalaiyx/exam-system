// Shared helper functions used by all pages.
// IMPORTANT: Always use textContent / el() instead of innerHTML for user text.

const TOKEN_KEY = "exam_session_token";

function getToken() {
  return localStorage.getItem(TOKEN_KEY) || "";
}

function setToken(token) {
  if (token) {
    localStorage.setItem(TOKEN_KEY, token);
  } else {
    localStorage.removeItem(TOKEN_KEY);
  }
}

function clearToken() {
  localStorage.removeItem(TOKEN_KEY);
}

async function apiRequest(url, options = {}) {
  const headers = Object.assign({}, options.headers || {});
  const token = getToken();
  if (token) {
    headers["Authorization"] = "Bearer " + token;
  }
  if (options.body && !headers["Content-Type"]) {
    headers["Content-Type"] = "application/json";
  }

  let response;
  try {
    response = await fetch(url, {
      method: options.method || "GET",
      headers,
      body: options.body ? JSON.stringify(options.body) : undefined,
      credentials: "same-origin"
    });
  } catch (err) {
    throw new Error("Could not reach the server. Please make sure the C++ server is running.");
  }

  let data = null;
  const contentType = response.headers.get("content-type") || "";
  if (contentType.includes("application/json")) {
    try {
      data = await response.json();
    } catch (err) {
      data = null;
    }
  }

  if (!response.ok) {
    const message = (data && data.message) ? data.message : ("Request failed (" + response.status + ")");
    const error = new Error(message);
    error.status = response.status;
    throw error;
  }

  return data;
}

function showAlert(id, message, type = "error") {
  const box = document.getElementById(id);
  if (!box) return;
  box.textContent = message;
  box.className = "alert alert-" + type;
}

function hideAlert(id) {
  const box = document.getElementById(id);
  if (!box) return;
  box.textContent = "";
  box.className = "alert hidden";
}

function el(tag, className, text) {
  const node = document.createElement(tag);
  if (className) node.className = className;
  if (text !== undefined && text !== null) node.textContent = String(text);
  return node;
}

function formatDate(epochSeconds) {
  if (!epochSeconds) return "-";
  const date = new Date(Number(epochSeconds) * 1000);
  return date.toLocaleString(undefined, {
    day: "2-digit",
    month: "short",
    year: "numeric",
    hour: "2-digit",
    minute: "2-digit"
  });
}

function formatDuration(seconds) {
  const total = Math.max(0, Math.floor(Number(seconds) || 0));
  const mins = Math.floor(total / 60);
  const secs = total % 60;
  return String(mins).padStart(2, "0") + ":" + String(secs).padStart(2, "0");
}

function setupPasswordToggle(buttonId, inputId) {
  const btn = document.getElementById(buttonId);
  const input = document.getElementById(inputId);
  if (!btn || !input) return;
  btn.addEventListener("click", () => {
    const showing = input.type === "text";
    input.type = showing ? "password" : "text";
    btn.textContent = showing ? "Show" : "Hide";
  });
}

async function logoutUser() {
  try {
    await apiRequest("/api/logout", { method: "POST" });
  } catch (err) {
    // Still clear local token and leave safely.
  }
  clearToken();
  window.location.href = "/login.html";
}

async function requireSession(expectedRole) {
  try {
    const data = await apiRequest("/api/me");
    const user = data.user;
    if (expectedRole && user.role !== expectedRole) {
      window.location.href = user.homePage || "/login.html";
      return null;
    }
    return user;
  } catch (err) {
    clearToken();
    window.location.href = "/login.html";
    return null;
  }
}
