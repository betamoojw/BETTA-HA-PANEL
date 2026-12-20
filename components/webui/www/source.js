// SPDX-License-Identifier: LicenseRef-FNCL-1.1 | Copyright (c) 2026 andre68723
// Plain static servers only. The firmware and local editor assemble the page before serving it.
async function loadEditorSource() {
  const slots = document.querySelectorAll("template[data-part]");
  await Promise.all(Array.from(slots, async slot => {
    const path = "/parts/" + slot.dataset.part + ".html";
    const response = await fetch(path);
    if (!response.ok) throw new Error(path + " (HTTP " + response.status + ")");
    slot.outerHTML = await response.text();
  }));

  // state.js captures the form elements once. Start the classic scripts in order after all inserts.
  const scripts = document.getElementById("editorScripts");
  for (const tag of scripts.content.querySelectorAll("script")) {
    const script = document.createElement("script");
    script.async = false;
    script.src = tag.getAttribute("src");
    document.body.append(script);
  }
  scripts.remove();
}

loadEditorSource().catch(error => {
  document.body.textContent = "Could not load the editor. " + error.message;
});
