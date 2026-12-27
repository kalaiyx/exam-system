const state = {
  attemptId: null,
  questions: [],
  currentIndex: 0,
  answers: {}, // questionId -> { chosenOption, marked }
  visited: {}, // questionId -> true
  remainingSeconds: 600,
  timerId: null,
  submitting: false
};

function getAnswerState(qid) {
  if (!state.answers[qid]) {
    state.answers[qid] = { chosenOption: "", marked: false };
  }
  return state.answers[qid];
}

function updateTimerDisplay() {
  const timerBox = document.getElementById("timerBox");
  const timerText = document.getElementById("timerText");
  timerText.textContent = formatDuration(state.remainingSeconds);

  if (state.remainingSeconds <= 60) {
    timerBox.classList.add("timer-danger");
  } else {
    timerBox.classList.remove("timer-danger");
  }
}

function startTimer() {
  if (state.timerId) clearInterval(state.timerId);
  updateTimerDisplay();

  state.timerId = setInterval(() => {
    state.remainingSeconds -= 1;
    if (state.remainingSeconds <= 0) {
      state.remainingSeconds = 0;
      updateTimerDisplay();
      clearInterval(state.timerId);
      submitExam(true);
      return;
    }
    updateTimerDisplay();
  }, 1000);
}

function renderPalette() {
  const grid = document.getElementById("paletteGrid");
  grid.textContent = "";

  state.questions.forEach((q, idx) => {
    const ans = getAnswerState(q.id);
    let cls = "palette-btn ";
    if (ans.marked) {
      cls += "state-review";
    } else if (ans.chosenOption) {
      cls += "state-answered";
    } else if (state.visited[q.id]) {
      cls += "state-not-answered";
    } else {
      cls += "state-not-visited";
    }
    if (idx === state.currentIndex) {
      cls += " current";
    }

    const btn = el("button", cls, String(idx + 1));
    btn.type = "button";
    btn.addEventListener("click", () => {
      state.currentIndex = idx;
      renderQuestion();
    });
    grid.appendChild(btn);
  });
}

function renderQuestion() {
  const q = state.questions[state.currentIndex];
  if (!q) return;

  state.visited[q.id] = true;
  const ans = getAnswerState(q.id);

  document.getElementById("questionNumber").textContent =
    "Question " + (state.currentIndex + 1) + " of " + state.questions.length;
  document.getElementById("questionSubject").textContent = q.subject;
  document.getElementById("questionText").textContent = q.question;

  const optionsList = document.getElementById("optionsList");
  optionsList.textContent = "";

  const items = [
    ["A", q.optionA],
    ["B", q.optionB],
    ["C", q.optionC],
    ["D", q.optionD]
  ];

  for (const [key, label] of items) {
    const btn = el("button", "option-item" + (ans.chosenOption === key ? " selected" : ""));
    btn.type = "button";
    btn.appendChild(el("span", "option-key", key));
    btn.appendChild(el("span", "", label));
    btn.addEventListener("click", () => {
      ans.chosenOption = key;
      renderQuestion();
      saveCurrentQuestion(q.id);
    });
    optionsList.appendChild(btn);
  }

  document.getElementById("prevBtn").disabled = state.currentIndex === 0;
  document.getElementById("markBtn").textContent = ans.marked ? "Unmark Review" : "Mark for Review";
  document.getElementById("saveNextBtn").textContent =
    state.currentIndex === state.questions.length - 1 ? "Save" : "Save & Next";

  renderPalette();
}

async function saveCurrentQuestion(questionId) {
  const ans = getAnswerState(questionId);
  try {
    await apiRequest("/api/exam/save", {
      method: "POST",
      body: {
        attemptId: state.attemptId,
        questionId,
        chosenOption: ans.chosenOption,
        marked: ans.marked
      }
    });
  } catch (err) {
    if (err.status === 409) {
      submitExam(true);
    } else {
      showAlert("examAlert", err.message, "error");
    }
  }
}

function openConfirmModal() {
  let answeredCount = 0;
  let markedCount = 0;
  for (const q of state.questions) {
    const a = getAnswerState(q.id);
    if (a.chosenOption) answeredCount += 1;
    if (a.marked) markedCount += 1;
  }
  const unanswered = state.questions.length - answeredCount;
  document.getElementById("confirmSummary").textContent =
    "Answered: " + answeredCount + " | Unanswered: " + unanswered + " | Marked for Review: " + markedCount +
    ". Once submitted, you cannot change your answers.";
  document.getElementById("confirmModal").classList.remove("hidden");
}

function closeConfirmModal() {
  document.getElementById("confirmModal").classList.add("hidden");
}

async function submitExam(auto = false) {
  if (state.submitting) return;
  state.submitting = true;
  closeConfirmModal();
  if (state.timerId) clearInterval(state.timerId);

  if (auto) {
    showAlert("examAlert", "Time is up! Auto-submitting your exam...", "info");
  }

  try {
    await apiRequest("/api/exam/submit", {
      method: "POST",
      body: { attemptId: state.attemptId }
    });
    window.location.href = "/result.html?attemptId=" + encodeURIComponent(state.attemptId);
  } catch (err) {
    if (err.status === 409) {
      window.location.href = "/result.html?attemptId=" + encodeURIComponent(state.attemptId);
      return;
    }
    showAlert("examAlert", err.message, "error");
    state.submitting = false;
  }
}

document.getElementById("prevBtn").addEventListener("click", () => {
  if (state.currentIndex > 0) {
    state.currentIndex -= 1;
    renderQuestion();
  }
});

document.getElementById("clearBtn").addEventListener("click", () => {
  const q = state.questions[state.currentIndex];
  if (!q) return;
  const ans = getAnswerState(q.id);
  ans.chosenOption = "";
  renderQuestion();
  saveCurrentQuestion(q.id);
});

document.getElementById("markBtn").addEventListener("click", () => {
  const q = state.questions[state.currentIndex];
  if (!q) return;
  const ans = getAnswerState(q.id);
  ans.marked = !ans.marked;
  renderQuestion();
  saveCurrentQuestion(q.id);
});

document.getElementById("saveNextBtn").addEventListener("click", async () => {
  const q = state.questions[state.currentIndex];
  if (!q) return;
  await saveCurrentQuestion(q.id);
  if (state.currentIndex < state.questions.length - 1) {
    state.currentIndex += 1;
    renderQuestion();
  }
});

document.getElementById("submitBtn").addEventListener("click", openConfirmModal);
document.getElementById("headerSubmitBtn").addEventListener("click", openConfirmModal);
document.getElementById("cancelSubmitBtn").addEventListener("click", closeConfirmModal);
document.getElementById("confirmSubmitBtn").addEventListener("click", () => submitExam(false));

async function initExam() {
  const user = await requireSession("student");
  if (!user) return;

  try {
    const data = await apiRequest("/api/exam/start", { method: "POST" });
    if (data.autoSubmitted) {
      window.location.href = "/result.html?attemptId=" + encodeURIComponent(data.attemptId);
      return;
    }

    state.attemptId = data.attemptId;
    state.questions = data.questions || [];
    state.remainingSeconds = Number(data.remainingSeconds || 600);

    const saved = data.savedAnswers || {};
    for (const qid of Object.keys(saved)) {
      state.answers[Number(qid)] = {
        chosenOption: saved[qid].chosenOption || "",
        marked: Boolean(saved[qid].marked)
      };
      state.visited[Number(qid)] = true;
    }

    renderQuestion();
    startTimer();
  } catch (err) {
    showAlert("examAlert", err.message, "error");
  }
}

initExam();
