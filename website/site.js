// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Vermilion Editor's website: a Copy button on each command box, and a viewer that opens a
// screenshot over the page. Every page works without this file.
(function () {
  "use strict";

  // Copy buttons: one per command box (<div class="cmd"><pre>...</pre></div>).
  function copyText(text, done) {
    if (navigator.clipboard && window.isSecureContext) {
      navigator.clipboard.writeText(text).then(done, function () {});
      return;
    }
    const area = document.createElement("textarea");
    area.value = text;
    area.setAttribute("readonly", "");
    area.style.position = "absolute";
    area.style.left = "-9999px";
    document.body.appendChild(area);
    area.select();
    try {
      if (document.execCommand("copy")) {
        done();
      }
    } catch (e) {
      // Nothing to do: the text can still be selected by hand.
    }
    document.body.removeChild(area);
  }

  document.querySelectorAll(".cmd").forEach(function (box) {
    const pre = box.querySelector("pre");
    if (!pre) {
      return;
    }
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = "Copy";
    button.setAttribute("aria-label", "Copy these commands");
    button.addEventListener("click", function () {
      copyText(pre.textContent.replace(/\n+$/, "") + "\n", function () {
        button.textContent = "Copied";
        setTimeout(function () {
          button.textContent = "Copy";
        }, 2000);
      });
    });
    const bar = document.createElement("div");
    bar.className = "cmdbar";
    const label = document.createElement("span");
    label.textContent = pre.textContent.trim().indexOf("\n") >= 0 ? "Commands" : "Command";
    bar.appendChild(label);
    bar.appendChild(button);
    box.insertBefore(bar, pre);
  });

  // The screenshot viewer: a link with class "view" opens its picture over the page; a click or
  // Escape closes it. Without the script the link opens the picture itself.
  let viewer = null;
  let opener = null;

  function close() {
    if (!viewer) {
      return;
    }
    viewer.remove();
    viewer = null;
    document.removeEventListener("keydown", onKey);
    if (opener) {
      opener.focus();
    }
  }

  function onKey(event) {
    if (event.key === "Escape") {
      close();
    }
  }

  document.querySelectorAll("a.view").forEach(function (link) {
    link.addEventListener("click", function (event) {
      if (event.ctrlKey || event.metaKey || event.shiftKey || event.button !== 0) {
        return;
      }
      event.preventDefault();
      opener = link;
      viewer = document.createElement("div");
      viewer.className = "viewer";
      viewer.setAttribute("role", "dialog");
      viewer.setAttribute("aria-modal", "true");
      viewer.setAttribute("aria-label", "Screenshot");
      viewer.tabIndex = -1;
      const img = document.createElement("img");
      img.src = link.getAttribute("href");
      const inner = link.querySelector("img");
      img.alt = inner ? inner.alt : "";
      const caption = document.createElement("p");
      caption.textContent = (link.dataset.caption || "") + " Click or press Escape to close.";
      viewer.appendChild(img);
      viewer.appendChild(caption);
      viewer.addEventListener("click", close);
      document.body.appendChild(viewer);
      document.addEventListener("keydown", onKey);
      viewer.focus();
    });
  });
})();
