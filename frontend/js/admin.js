document.getElementById("logoutBtn").addEventListener("click", logoutUser);

const tabResults = document.getElementById("tabResults");
const tabQuestions = document.getElementById("tabQuestions");
const resultsPanel = document.getElementById("resultsPanel");
const questionsPanel = document.getElementById("questionsPanel");

let allQuestions = [];

function switchTab(tab) {
  if (tab === "results") {
    tabResults.classList.add("active");
    tabQuestions.classList.remove("active");
    resultsPanel.classList.remove("hidden");
    questionsPanel.classList.add("hidden");
  } else {
    tabQuestions.classList.add("active");
    tabResults.classList.remove("active");
    questionsPanel.classList.remove("hidden");
    resultsPanel.classList.add("hidden");
  }
}

tabResults.addEventListener("click", () => switchTab("results"));
tabQuestions.addEventListener("click", () => {
  switchTab("questions");
  loadQuestions();
});

document.getElementById("exportCsvBtn").addEventListener("click", () => {
  window.location.href = "/api/admin/export";
});

document.getElementById("searchBtn").addEventListener("click", () => {
  const q = document.getElementById("searchInput").value.trim();
  loadResults(q);
});

document.getElementById("resetSearchBtn").addEventListener("click", () => {
  document.getElementById("searchInput").value = "";
  loadResults("");
});

async function loadResults(registerNo = "") {
  try {
    const query = registerNo ? ("?registerNo=" + encodeURIComponent(registerNo)) : "";
    const data = await apiRequest("/api/admin/results" + query);

    if (data.stats) {
      document.getElementById("statStudents").textContent = data.stats.totalStudents;
      document.getElementById("statPass").textContent = data.stats.passCount;
      document.getElementById("statFail").textContent = data.stats.failCount;
    }

    const tbody = document.getElementById("resultsBody");
    tbody.textContent = "";

    if (!data.results || data.results.length === 0) {
      const tr = el("tr");
      const td = el("td", "empty-state", "No results found.");
      td.colSpan = 8;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }

    for (const r of data.results) {
      const tr = el("tr");
      tr.appendChild(el("td", "", "#" + r.rank));
      tr.appendChild(el("td", "", r.name));
      tr.appendChild(el("td", "", r.registerNo));
      tr.appendChild(el("td", "", r.score + " / " + r.total));
      tr.appendChild(el("td", "", Number(r.percentage).toFixed(1) + "%"));

      const statusTd = el("td");
      statusTd.appendChild(
        el("span", r.status === "PASS" ? "badge badge-pass" : "badge badge-fail", r.status)
      );
      tr.appendChild(statusTd);

      tr.appendChild(el("td", "", formatDate(r.submitTime || r.startTime)));

      const actionTd = el("td");
      const link = el("a", "btn btn-outline btn-sm", "View");
      link.href = "/result.html?attemptId=" + encodeURIComponent(r.attemptId);
      actionTd.appendChild(link);
      tr.appendChild(actionTd);

      tbody.appendChild(tr);
    }
  } catch (err) {
    showAlert("adminAlert", err.message, "error");
  }
}

async function loadQuestions() {
  try {
    const data = await apiRequest("/api/admin/questions");
    allQuestions = data.questions || [];
    document.getElementById("questionCount").textContent = String(allQuestions.length);

    const tbody = document.getElementById("questionsBody");
    tbody.textContent = "";

    if (allQuestions.length === 0) {
      const tr = el("tr");
      const td = el("td", "empty-state", "No questions yet. Add one above.");
      td.colSpan = 5;
      tr.appendChild(td);
      tbody.appendChild(tr);
      return;
    }

    for (const q of allQuestions) {
      const tr = el("tr");
      tr.appendChild(el("td", "", String(q.id)));

      const subTd = el("td");
      subTd.appendChild(el("span", "badge badge-subject", q.subject));
      tr.appendChild(subTd);

      tr.appendChild(el("td", "", q.question));
      tr.appendChild(el("td", "", q.answer));

      const actTd = el("td");
      actTd.style.whiteSpace = "nowrap";

      const editBtn = el("button", "btn btn-outline btn-sm", "Edit");
      editBtn.type = "button";
      editBtn.style.marginRight = "6px";
      editBtn.addEventListener("click", () => startEdit(q));

      const delBtn = el("button", "btn btn-danger btn-sm", "Delete");
      delBtn.type = "button";
      delBtn.addEventListener("click", () => deleteQuestion(q.id));

      actTd.appendChild(editBtn);
      actTd.appendChild(delBtn);
      tr.appendChild(actTd);

      tbody.appendChild(tr);
    }
  } catch (err) {
    showAlert("adminAlert", err.message, "error");
  }
}

function resetQuestionForm() {
  document.getElementById("editQuestionId").value = "";
  document.getElementById("questionForm").reset();
  document.getElementById("questionFormTitle").textContent = "Add New Question";
  document.getElementById("saveQuestionBtn").textContent = "Add Question";
  document.getElementById("cancelEditBtn").classList.add("hidden");
}

function startEdit(q) {
  document.getElementById("editQuestionId").value = String(q.id);
  document.getElementById("qSubject").value = q.subject;
  document.getElementById("qAnswer").value = q.answer;
  document.getElementById("qText").value = q.question;
  document.getElementById("qOptA").value = q.optionA;
  document.getElementById("qOptB").value = q.optionB;
  document.getElementById("qOptC").value = q.optionC;
  document.getElementById("qOptD").value = q.optionD;
  document.getElementById("questionFormTitle").textContent = "Edit Question #" + q.id;
  document.getElementById("saveQuestionBtn").textContent = "Update Question";
  document.getElementById("cancelEditBtn").classList.remove("hidden");
  window.scrollTo({ top: 0, behavior: "smooth" });
}

document.getElementById("cancelEditBtn").addEventListener("click", resetQuestionForm);

async function deleteQuestion(id) {
  try {
    const data = await apiRequest("/api/admin/questions/" + id, { method: "DELETE" });
    showAlert("adminAlert", data.message, "success");
    loadQuestions();
  } catch (err) {
    showAlert("adminAlert", err.message, "error");
  }
}

document.getElementById("questionForm").addEventListener("submit", async (e) => {
  e.preventDefault();
  hideAlert("adminAlert");

  const id = document.getElementById("editQuestionId").value;
  const payload = {
    subject: document.getElementById("qSubject").value,
    answer: document.getElementById("qAnswer").value,
    question: document.getElementById("qText").value.trim(),
    optionA: document.getElementById("qOptA").value.trim(),
    optionB: document.getElementById("qOptB").value.trim(),
    optionC: document.getElementById("qOptC").value.trim(),
    optionD: document.getElementById("qOptD").value.trim()
  };

  if (!payload.question || !payload.optionA || !payload.optionB || !payload.optionC || !payload.optionD) {
    showAlert("adminAlert", "Please fill in the question and all four options.", "error");
    return;
  }

  try {
    if (id) {
      const data = await apiRequest("/api/admin/questions/" + id, {
        method: "PUT",
        body: payload
      });
      showAlert("adminAlert", data.message, "success");
    } else {
      const data = await apiRequest("/api/admin/questions", {
        method: "POST",
        body: payload
      });
      showAlert("adminAlert", data.message, "success");
    }
    resetQuestionForm();
    loadQuestions();
  } catch (err) {
    showAlert("adminAlert", err.message, "error");
  }
});

async function initAdmin() {
  const user = await requireSession("admin");
  if (!user) return;
  document.getElementById("adminChip").textContent = user.name + " (" + user.registerNo + ")";
  loadResults("");
}

initAdmin();
