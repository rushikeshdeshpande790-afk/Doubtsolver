setupBackButtonGuard();

async function initAdmin() {
  const currentUser = await requireAuth("faculty");
  if (!currentUser) return;
  document.getElementById("userDisplay").textContent =
    currentUser.fullName + " (" + currentUser.username + ")";

  document.getElementById("refreshDoubtsBtn").addEventListener("click", loadDoubts);
  await loadDoubts();
}

async function loadDoubts() {
  const container = document.getElementById("adminDoubtsList");
  container.textContent = "";

  try {
    const data = await api("/api/faculty/doubts");
    const doubts = data.doubts || [];
    const openCount = doubts.filter((doubt) => doubt.status !== "answered").length;
    const answeredCount = doubts.length - openCount;
    document.getElementById("facultySummary").innerHTML =
      '<div class="summary-card"><strong>' + doubts.length + '</strong><span>Total doubts</span></div>' +
      '<div class="summary-card open-summary"><strong>' + openCount + '</strong><span>Need response</span></div>' +
      '<div class="summary-card"><strong>' + answeredCount + '</strong><span>Answered</span></div>';

    if (doubts.length === 0) {
      const empty = el("div", "empty-state");
      empty.appendChild(el("div", "empty-icon", "✓"));
      empty.appendChild(el("h3", "", "All caught up"));
      empty.appendChild(el("p", "hint", "No student doubts are waiting."));
      container.appendChild(empty);
      return;
    }

    [...doubts].reverse().forEach((doubt) => {
      const card = el("article", "doubt-card");
      const head = el("div", "doubt-card-head");
      head.appendChild(el("span", "subject-chip", doubt.subject));
      head.appendChild(el("span",
        "status-pill " + (doubt.status === "answered" ? "status-answered" : "status-open"),
        doubt.status === "answered" ? "Answered" : "Open"));
      card.appendChild(head);
      card.appendChild(el("p", "hint", "Asked by " + doubt.student + " (" + doubt.username + ")"));
      card.appendChild(el("p", "question-text", doubt.question));

      if (doubt.answer) {
        const existing = el("p", "hint", "Current answer: " + doubt.answer);
        existing.style.marginTop = "10px";
        card.appendChild(existing);
      }

      const form = el("form");
      form.style.marginTop = "10px";
      const textarea = el("textarea");
      textarea.rows = 3;
      textarea.placeholder = "Type your answer...";
      textarea.required = true;
      textarea.value = doubt.answer || "";
      const button = el("button", "btn btn-primary btn-sm", doubt.status === "answered" ? "Update Answer" : "Submit Answer");
      button.type = "submit";
      button.style.marginTop = "8px";

      form.appendChild(textarea);
      form.appendChild(button);
      form.addEventListener("submit", async (event) => {
        event.preventDefault();
        button.disabled = true;
        try {
          await api("/api/faculty/doubts/" + encodeURIComponent(doubt.id) + "/answer", {
            method: "POST",
            body: JSON.stringify({ answer: textarea.value.trim() })
          });
          showMessage("adminMsg", "Answer saved.", "success");
          await loadDoubts();
        } catch (err) {
          showMessage("adminMsg", err.message, "error");
          button.disabled = false;
        }
      });

      card.appendChild(form);
      container.appendChild(card);
    });
  } catch (err) {
    showMessage("adminMsg", err.message, "error");
  }
}

initAdmin();
