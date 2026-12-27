setupPasswordToggle("togglePassword", "password");
setupPasswordToggle("toggleConfirmPassword", "confirmPassword");

const registerForm = document.getElementById("registerForm");
const registerBtn = document.getElementById("registerBtn");

// Keep registration boxes blank every time the page loads or is reopened.
window.addEventListener("pageshow", () => {
  registerForm.reset();
});

registerForm.addEventListener("submit", async (e) => {
  e.preventDefault();
  hideAlert("registerAlert");

  const name = document.getElementById("name").value.trim();
  const registerNo = document.getElementById("registerNo").value.trim();
  const password = document.getElementById("password").value;
  const confirmPassword = document.getElementById("confirmPassword").value;

  if (name.length < 2) {
    showAlert("registerAlert", "Please enter your full name (at least 2 characters).", "error");
    return;
  }
  if (registerNo.length < 3) {
    showAlert("registerAlert", "Register number must be at least 3 characters.", "error");
    return;
  }
  if (password.length < 6) {
    showAlert("registerAlert", "Password must be at least 6 characters long.", "error");
    return;
  }
  if (password !== confirmPassword) {
    showAlert("registerAlert", "Password and confirm password do not match.", "error");
    return;
  }

  registerBtn.disabled = true;
  registerBtn.textContent = "Creating account...";

  try {
    const data = await apiRequest("/api/register", {
      method: "POST",
      body: { name, registerNo, password, confirmPassword }
    });
    showAlert("registerAlert", data.message + " Redirecting to login...", "success");
    registerForm.reset();
    setTimeout(() => {
      window.location.href = "/login.html";
    }, 1000);
  } catch (err) {
    showAlert("registerAlert", err.message, "error");
    registerBtn.disabled = false;
    registerBtn.textContent = "Create Account";
  }
});
