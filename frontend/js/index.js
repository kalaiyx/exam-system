// Landing page: if the user already has a valid session, send them to their home page.
(async () => {
  if (!getToken()) return;
  try {
    const data = await apiRequest("/api/me");
    if (data && data.user && data.user.homePage) {
      window.location.href = data.user.homePage;
    }
  } catch (err) {
    clearToken();
  }
})();
