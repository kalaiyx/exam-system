setupPasswordToggle("togglePassword", "password");

const loginForm = document.getElementById("loginForm");
const loginBtn = document.getElementById("loginBtn");

// Keep login boxes blank unless the user chooses to save them in the browser pop-up.
window.addEventListener("pageshow", () => {
  loginForm.reset();
});

loginForm.addEventListener("submit", async (e) => {
  e.preventDefault();
  hideAlert("loginAlert");

  const registerNo = document.getElementById("registerNo").value.trim();
  const password = document.getElementById("password").value;

  if (!registerNo || !password) {
    showAlert("loginAlert", "Please enter both register number and password.", "error");
    return;
  }

  loginBtn.disabled = true;
  loginBtn.textContent = "Logging in...";

  try {
    const data = await apiRequest("/api/login", {
      method: "POST",
      body: { registerNo, password }
    });
    setToken(data.token);
    window.location.href = data.redirect || "/dashboard.html";
  } catch (err) {
    showAlert("loginAlert", err.message, "error");
    loginBtn.disabled = false;
    loginBtn.textContent = "Login";
  }
});
