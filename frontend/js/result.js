document.getElementById("logoutBtn").addEventListener("click", logoutUser);

function buildSvgIcon(isPass) {
  const svgNS = "http://www.w3.org/2000/svg";
  const svg = document.createElementNS(svgNS, "svg");
  svg.setAttribute("viewBox", "0 0 96 96");
  svg.setAttribute("class", "result-svg");

  const circle = document.createElementNS(svgNS, "circle");
  circle.setAttribute("cx", "48");
  circle.setAttribute("cy", "48");
  circle.setAttribute("r", "42");
  circle.setAttribute("class", isPass ? "tick-circle" : "cross-circle");
  svg.appendChild(circle);

  const path = document.createElementNS(svgNS, "path");
  if (isPass) {
    path.setAttribute("d", "M28 50 L42 64 L69 34");
    path.setAttribute("class", "tick-path");
  } else {
    path.setAttribute("d", "M33 33 L63 63 M63 33 L33 63");
    path.setAttribute("class", "cross-path");
  }
  svg.appendChild(path);
  return svg;
}

function triggerConfetti() {
  const layer = document.getElementById("confettiLayer");
  layer.textContent = "";
  const colors = ["#16a34a", "#1e3a8a", "#2563eb", "#f59e0b", "#10b981"];

  for (let i = 0; i < 42; i++) {
    const piece = document.createElement("div");
    piece.className = "confetti-piece";
    piece.style.left = (Math.random() * 100) + "%";
    piece.style.background = colors[i % colors.length];
    piece.style.animationDelay = (Math.random() * 0.6) + "s";
    piece.style.transform = "rotate(" + (Math.random() * 360) + "deg)";
    layer.appendChild(piece);
  }

  setTimeout(() => {
    layer.textContent = "";
  }, 3000);
}

function optionText(item, key) {
  if (key === "A") return item.optionA;
  if (key === "B") return item.optionB;
  if (key === "C") return item.optionC;
  if (key === "D") return item.optionD;
  return "Not Answered";
}

async function loadResult() {
  const user = await requireSession();
  if (!user) return;

  if (user.role === "admin") {
    document.getElementById("homeLink").href = "/admin.html";
    document.getElementById("backBtn").href = "/admin.html";
    document.getElementById("backBtn").textContent = "Back to Admin";
  }

  const params = new URLSearchParams(window.location.search);
  const attemptId = params.get("attemptId");
  if (!attemptId) {
    showAlert("resultAlert", "No exam attempt specified.", "error");
    return;
  }

  try {
    const data = await apiRequest("/api/results/" + encodeURIComponent(attemptId));
    const r = data.result;
    const isPass = r.status === "PASS";

    const hero = document.getElementById("resultHero");
    hero.classList.remove("hidden");
    if (!isPass) {
      hero.classList.add("fail-drop");
    }

    const iconWrap = document.getElementById("resultIconWrap");
    iconWrap.textContent = "";
    iconWrap.appendChild(buildSvgIcon(isPass));

    const statusEl = document.getElementById("resultStatus");
    statusEl.textContent = r.status;
    statusEl.className = "result-status " + (isPass ? "pass" : "fail");

    document.getElementById("resultScore").textContent =
      r.score + " / " + r.total + " (" + Number(r.percentage).toFixed(1) + "%)";

    document.getElementById("resultMessage").textContent = isPass
      ? "You cooked! W result."
      : "Not this time. Lock in and try again.";

    if (isPass) {
      triggerConfetti();
    }

    document.getElementById("statCorrect").textContent = r.correct;
    document.getElementById("statWrong").textContent = r.wrong;
    document.getElementById("statSkipped").textContent = r.skipped;
    document.getElementById("statTime").textContent = formatDuration(r.timeTakenSeconds);
    document.getElementById("statsGrid").classList.remove("hidden");

    // Subject-wise bars
    const subjectBars = document.getElementById("subjectBars");
    subjectBars.textContent = "";
    for (const s of r.subjects || []) {
      const pct = s.total > 0 ? Math.round((s.correct / s.total) * 100) : 0;
      const row = el("div", "subject-bar-row");
      const top = el("div", "subject-bar-top");
      top.appendChild(el("span", "", s.subject));
      top.appendChild(el("span", "", s.correct + " / " + s.total + " (" + pct + "%)"));

      const track = el("div", "bar-track");
      const fill = el("div", "bar-fill");
      fill.style.width = pct + "%";
      track.appendChild(fill);

      row.appendChild(top);
      row.appendChild(track);
      subjectBars.appendChild(row);
    }
    document.getElementById("subjectCard").classList.remove("hidden");

    // Answer review
    const reviewList = document.getElementById("reviewList");
    reviewList.textContent = "";
    (r.review || []).forEach((item, index) => {
      const card = el("div", "review-item " + item.outcome);

      const top = el("div", "question-meta");
      top.appendChild(el("span", "question-number", "Q" + (index + 1) + " • " + item.subject));
      let badgeCls = "badge badge-skipped";
      let badgeText = "SKIPPED";
      if (item.outcome === "correct") {
        badgeCls = "badge badge-pass";
        badgeText = "CORRECT";
      } else if (item.outcome === "wrong") {
        badgeCls = "badge badge-fail";
        badgeText = "WRONG";
      }
      top.appendChild(el("span", badgeCls, badgeText));
      card.appendChild(top);

      card.appendChild(el("p", "review-question", item.question));

      const yourAns = item.chosenOption
        ? (item.chosenOption + " — " + optionText(item, item.chosenOption))
        : "Skipped";
      const rightAns = item.correctOption + " — " + optionText(item, item.correctOption);

      card.appendChild(el("p", "review-detail", "Your Answer: " + yourAns));
      card.appendChild(el("p", "review-detail", "Correct Answer: " + rightAns));

      reviewList.appendChild(card);
    });
    document.getElementById("reviewCard").classList.remove("hidden");
  } catch (err) {
    showAlert("resultAlert", err.message, "error");
  }
}

loadResult();
