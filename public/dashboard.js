setupBackButtonGuard();

let currentUser = null;

async function initDashboard() {
  currentUser = await requireAuth("participant");
  if (!currentUser) return;

  document.getElementById("userDisplay").textContent =
    currentUser.fullName + " (" + currentUser.username + ")";

  setupDoubtForm();
  document.getElementById("refreshCommunityBtn").addEventListener("click", async () => {
    const button = document.getElementById("refreshCommunityBtn");
    button.disabled = true;
    button.textContent = "Refreshing...";
    await loadCommunityDoubts();
    button.disabled = false;
    button.textContent = "Refresh";
  });
  await loadDoubts();
}

function setupDoubtForm() {
  document.getElementById("doubtForm").addEventListener("submit", async (event) => {
    event.preventDefault();

    const subject = document.getElementById("doubtSubject").value.trim();
    const question = document.getElementById("doubtQuestion").value.trim();
    const button = document.getElementById("askBtn");

    if (!subject || !question) {
      showMessage("dashError", "Please enter both a subject and your doubt.", "error");
      return;
    }

    button.disabled = true;
    button.textContent = "Submitting...";
    showMessage("dashError", "");

    try {
      await api("/api/doubts", {
        method: "POST",
        body: JSON.stringify({ subject, question })
      });
      document.getElementById("doubtSubject").value = "";
      document.getElementById("doubtQuestion").value = "";
      showMessage("dashError", "Your doubt was submitted successfully.", "success");
      await loadDoubts();
    } catch (err) {
      showMessage("dashError", err.message, "error");
    } finally {
      button.disabled = false;
      button.textContent = "Submit Doubt";
    }
  });
}

function renderCommunityDoubts(doubts) {
  const container = document.getElementById("communityDoubtsList");
  container.textContent = "";

  const others = doubts
    .filter((doubt) => doubt.username !== currentUser.username)
    .sort((a, b) => (b.createdAt || 0) - (a.createdAt || 0));

  const answered = others.filter((doubt) => doubt.status === "answered").length;
  document.getElementById("communitySummary").innerHTML =
    '<span>' + others.length + ' shared</span><span>' + answered + ' answered</span>';

  if (others.length === 0) {
    const empty = el("div", "empty-state");
    empty.appendChild(el("div", "empty-icon", "?"));
    empty.appendChild(el("h3", "", "No community questions yet"));
    empty.appendChild(el("p", "hint", "Questions from other students will appear here."));
    container.appendChild(empty);
    return;
  }

  others.forEach((doubt) => {
    const card = el("article", "doubt-card community-doubt-card");
    const head = el("div", "doubt-card-head");
    head.appendChild(el("span", "subject-chip", doubt.subject));
    head.appendChild(el("span",
      "status-pill " + (doubt.status === "answered" ? "status-answered" : "status-open"),
      doubt.status === "answered" ? "Answered" : "Waiting"));
    card.appendChild(head);
    card.appendChild(el("p", "doubt-author",
      "Asked by " + doubt.student + " (" + doubt.username + ")"));
    card.appendChild(el("p", "question-text", doubt.question));

    if (doubt.answer) {
      const answer = el("div", "faculty-answer");
      answer.appendChild(el("span", "answer-label", "FACULTY RESPONSE"));
      answer.appendChild(el("p", "", doubt.answer));
      card.appendChild(answer);
    } else {
      card.appendChild(el("p", "waiting-note", "Faculty has not answered this question yet."));
    }

    container.appendChild(card);
  });
}

async function loadDoubts() {
  const container = document.getElementById("doubtsList");
  container.textContent = "";

  try {
    const ownData = await api("/api/doubts");
    const doubts = ownData.doubts || [];
    const answered = doubts.filter((doubt) => doubt.status === "answered").length;
    document.getElementById("doubtSummary").innerHTML =
      '<span>' + doubts.length + ' asked</span><span>' + answered + ' answered</span>';

    if (doubts.length === 0) {
      const empty = el("div", "empty-state");
      empty.appendChild(el("div", "empty-icon", "?"));
      empty.appendChild(el("h3", "", "No questions yet"));
      empty.appendChild(el("p", "hint", "Ask your first doubt using the form."));
      container.appendChild(empty);
    } else {
      [...doubts].reverse().forEach((doubt) => {
        const card = el("article", "doubt-card");
        const head = el("div", "doubt-card-head");
        head.appendChild(el("span", "subject-chip", doubt.subject));

        const status = el("span",
          "status-pill " + (doubt.status === "answered" ? "status-answered" : "status-open"),
          doubt.status === "answered" ? "Answered" : "Waiting");
        head.appendChild(status);
        card.appendChild(head);
        card.appendChild(el("p", "question-text", doubt.question));

        if (doubt.answer) {
          const answer = el("div", "faculty-answer");
          answer.appendChild(el("span", "answer-label", "FACULTY RESPONSE"));
          answer.appendChild(el("p", "", doubt.answer));
          card.appendChild(answer);
        } else {
          card.appendChild(el("p", "waiting-note", "Faculty will respond to this question soon."));
        }

        container.appendChild(card);
      });
    }
  } catch (err) {
    showMessage("dashError", err.message, "error");
  }

  await loadCommunityDoubts();
}

async function loadCommunityDoubts() {
  const container = document.getElementById("communityDoubtsList");
  container.textContent = "Loading community questions...";

  try {
    const data = await api("/api/doubts/community");
    renderCommunityDoubts(data.doubts || []);
  } catch (err) {
    container.textContent = "";
    const empty = el("div", "empty-state");
    empty.appendChild(el("div", "empty-icon", "!"));
    empty.appendChild(el("h3", "", "Could not load community questions"));
    empty.appendChild(el("p", "hint", err.message));
    container.appendChild(empty);
  }
}

initDashboard();
