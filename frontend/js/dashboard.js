const logoutBtn = document.getElementById("logoutBtn");
logoutBtn.addEventListener("click", logoutUser);

function goToExam() {
  window.location.href = "/exam.html";
}

document.getElementById("startExamBtn").addEventListener("click", goToExam);
document.getElementById("startExamBtnTop").addEventListener("click", goToExam);

async function loadDashboard() {
  const user = await requireSession("student");
  if (!user) return;

  document.getElementById("welcomeHeading").textContent = "Welcome, " + user.name + "!";
  document.getElementById("studentChip").textContent = user.name + " (" + user.registerNo + ")";

  try {
    const data = await apiRequest("/api/results/me");
    const best = data.best;
    const bestVal = document.getElementById("bestScoreValue");
    const bestSub = document.getElementById("bestScoreSub");

    if (best && best.hasAttempts) {
      bestVal.textContent = best.score + " / " + best.total;
      bestSub.textContent = "Highest percentage: " + Number(best.percentage).toFixed(1) + "%";
    } else {
      bestVal.textContent = "-";
      bestSub.textContent = "Complete your first exam to unlock your best score.";
    }

    const tbody = document.getElementById("attemptsBody");
    tbody.textContent = "";

    if (!data.results || data.results.length === 0) {
      const tr = el("tr");
      const td = el("td", "empty-state", "No attempts yet. Click Start Exam when you are ready!");
      td.colSpan = 5;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }

    for (const r of data.results) {
      const tr = el("tr");
      tr.appendChild(el("td", "", formatDate(r.submitTime || r.startTime)));
      tr.appendChild(el("td", "", r.score + " / " + r.total));
      tr.appendChild(el("td", "", Number(r.percentage).toFixed(1) + "%"));

      const statusTd = el("td");
      const badgeClass = r.status === "PASS" ? "badge badge-pass" : "badge badge-fail";
      statusTd.appendChild(el("span", badgeClass, r.status));
      tr.appendChild(statusTd);

      const actionTd = el("td");
      const viewLink = el("a", "btn btn-outline btn-sm", "View Result");
      viewLink.href = "/result.html?attemptId=" + encodeURIComponent(r.attemptId);
      actionTd.appendChild(viewLink);
      tr.appendChild(actionTd);

      tbody.appendChild(tr);
    }
  } catch (err) {
    showAlert("dashAlert", err.message, "error");
  }
}

loadDashboard();
