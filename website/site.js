// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Adam Hainstock (@adamjeremy-sk)
// Vermilion Editor's website: the switches for the dark palette and the classic look, the menus and
// looks of the picture on the front page, the buttons for the systems on the Download page, the
// comments under a post or a release, a Copy button on each command box, and a viewer that opens a
// screenshot over the page. Every page works without this file, in the light look.
(function () {
  "use strict";
  const root = document.documentElement;
  // The words that this file adds to a page: a translated page has its own in data-words on <body>.
  const words = Object.assign(
    { copy: "Copy", copied: "Copied", command: "Command", commands: "Commands",
      close: "Click or press Escape to close." },
    JSON.parse(document.body.dataset.words || "{}"));

  // The look of the page: the classes "gtk" and "dark" on <html>. What the visitor chooses is kept in
  // localStorage, which a private window may refuse: the choice then lasts for the page only. Who
  // has not chosen between light and dark gets what their system has, also when it changes. A short
  // script in each page's head puts the classes on before it is drawn. Other open pages follow.
  const system = window.matchMedia("(prefers-color-scheme: dark)");
  const shown = [];
  function kept(key) {
    try {
      return localStorage.getItem(key);
    } catch (e) {
      return null;
    }
  }
  function keep(key, value) {
    try {
      localStorage.setItem(key, value);
    } catch (e) {
      // Nothing to do: the page keeps the look until it is left.
    }
  }
  function showLook() {
    shown.forEach(function (show) { show(root.classList.contains("dark"), root.classList.contains("gtk")); });
  }
  let chosen = kept("vermilion-theme") !== null;
  function setDark(dark) {
    chosen = true;
    root.classList.toggle("dark", dark);
    keep("vermilion-theme", dark ? "dark" : "light");
    showLook();
  }
  function setGtk(gtk) {
    root.classList.toggle("gtk", gtk);
    keep("vermilion-look", gtk ? "gtk" : "classic");
    showLook();
  }
  system.addEventListener("change", function () {
    if (!chosen) {
      root.classList.toggle("dark", system.matches);
      showLook();
    }
  });

  // The menu of languages closes at a click beside it and at Escape, as a menu does.
  const tongues = document.querySelector(".tongues");
  if (tongues) {
    document.addEventListener("click", function (event) {
      if (!tongues.contains(event.target)) { tongues.open = false; }
    });
    tongues.addEventListener("keydown", function (event) {
      if (event.key === "Escape" && tongues.open) {
        tongues.open = false;
        tongues.querySelector("summary").focus();
      }
    });
  }

  window.addEventListener("storage", function (event) {
    if (event.key === "vermilion-theme") {
      chosen = event.newValue !== null;
      root.classList.toggle("dark", chosen ? event.newValue === "dark" : system.matches);
    } else if (event.key === "vermilion-look") {
      root.classList.toggle("gtk", event.newValue !== "classic");
    }
    showLook();
  });

  // The two switches of the header.
  document.querySelectorAll(".mode").forEach(function (mode) {
    const isDark = mode.dataset.mode === "dark";
    mode.addEventListener("click", function () {
      if (isDark) {
        setDark(!root.classList.contains("dark"));
      } else {
        setGtk(!root.classList.contains("gtk"));
      }
    });
    shown.push(function (dark, gtk) {
      mode.setAttribute("aria-checked", String(isDark ? dark : !gtk));
    });
    mode.parentElement.hidden = false;
  });

  // The front page's picture. A button for each look, which is the page's too.
  document.querySelectorAll("[data-look]").forEach(function (button) {
    const wantsDark = button.dataset.look.indexOf("dark") >= 0;
    const wantsGtk = button.dataset.look.indexOf("gtk") >= 0;
    button.addEventListener("click", function () {
      setDark(wantsDark);
      setGtk(wantsGtk);
    });
    shown.push(function (dark, gtk) {
      button.setAttribute("aria-pressed", String(dark === wantsDark && gtk === wantsGtk));
    });
    button.closest(".try").hidden = false;
  });
  showLook();

  // And its menus, which open as a program's do: with a click on their names, in the picture or on
  // the buttons below it; with one open, the pointer moves to the next; a second click, or one
  // beside it, closes it. The line under the picture tells what is in the menu.
  const film = document.querySelector(".film[data-names]");
  if (film) {
    const row = document.querySelector('[data-choose="menu"]');
    const saying = document.querySelector(".saying");
    const sayings = Array.from(document.querySelectorAll(".sayings li"));
    // Where each menu's name stands in the picture, from the left, and how wide it is, in percent.
    const places = [[0.4, 4.6], [5, 5], [10, 7.4], [17.4, 5.8], [23.2, 5.6], [28.8, 5.4]];
    let open = 5; // Tools, the fifth: the picture as it comes
    let slid = 0; // the menu that the pointer has just opened, which the click on it then leaves open
    const buttons = [];
    const shut = document.createElement("button");
    const show = function (n) {
      open = n;
      film.style.setProperty("--frame", String(open));
      saying.textContent = sayings[open].textContent;
      shut.hidden = open === 0;
      buttons.forEach(function (button, i) { button.setAttribute("aria-pressed", String(i + 1 === open)); });
    };
    // The buttons in the picture are for the pointer; the keyboard and a screen reader have the row.
    const place = function (button) {
      button.type = "button";
      button.tabIndex = -1;
      button.setAttribute("aria-hidden", "true");
      film.appendChild(button);
    };
    shut.className = "shut";
    shut.addEventListener("click", function () { show(0); });
    place(shut);
    film.dataset.names.split(", ").forEach(function (name, i) {
      const button = document.createElement("button");
      button.type = "button";
      button.textContent = name;
      button.addEventListener("click", function () { show(open === i + 1 ? 0 : i + 1); });
      buttons.push(button);
      row.appendChild(button);
      const spot = document.createElement("button");
      spot.style.left = places[i][0] + "%";
      spot.style.width = places[i][1] + "%";
      spot.addEventListener("pointerenter", function (event) {
        slid = 0;
        if (event.pointerType === "mouse" && open > 0 && open !== i + 1) {
          slid = i + 1;
          show(i + 1);
        }
      });
      spot.addEventListener("click", function () {
        show(slid !== i + 1 && open === i + 1 ? 0 : i + 1);
        slid = 0;
      });
      place(spot);
    });
    show(open);
  }

  // The Download page: a button for each system, and the commands of the chosen one alone. An
  // address with a system's name, as download.html#fedora, opens the page at it.
  const pick = document.querySelector(".pick");
  if (pick) {
    const systems = Array.from(document.querySelectorAll(".sys"));
    const choose = function (id) {
      systems.forEach(function (one) { one.hidden = one.id !== id; });
      pick.querySelectorAll("button").forEach(function (button) {
        button.setAttribute("aria-pressed", String(button.dataset.system === id));
      });
    };
    const named = function () {
      const id = location.hash.slice(1);
      return systems.some(function (one) { return one.id === id; }) ? id : null;
    };
    pick.addEventListener("click", function (event) {
      const button = event.target.closest("button");
      if (button) {
        choose(button.dataset.system);
        history.replaceState(null, "", "#" + button.dataset.system);
      }
    });
    window.addEventListener("hashchange", function () {
      if (named()) { choose(named()); }
    });
    choose(named() || systems[0].id);
    pick.hidden = false;
  }

  // The comments, which are a discussion on GitHub that giscus shows in a frame. Nothing is asked of
  // giscus until the visitor opens them: with the button, with a link to #comments, or by coming back
  // from signing in, when giscus has put its word into the address. Without this file, or when
  // giscus cannot be reached, a link leads to the discussions on GitHub.
  const talk = document.querySelector(".talk");
  if (talk) {
    const giscus = "https://giscus.app";
    const inside = talk.querySelector(".in");
    const link = talk.querySelector(".cmtop .btn");
    const button = document.createElement("button");
    // giscus has a stylesheet of ours for each look, and fetches it by its whole address.
    const theme = function () {
      const name = (root.classList.contains("gtk") ? "" : "classic-") +
        (root.classList.contains("dark") ? "dark" : "light") + ".css";
      return new URL(talk.dataset.themes + name, document.baseURI).href;
    };
    const load = function () {
      const script = document.createElement("script");
      script.src = giscus + "/client.js";
      script.async = true;
      script.crossOrigin = "anonymous";
      Object.assign(script.dataset, {
        repo: "adamjeremy-sk/Vermilion-Editor", repoId: "R_kgDOVjOwFQ",
        category: "Comments", categoryId: "DIC_kwDOVjOwFc4DOdIe",
        mapping: "specific", term: talk.dataset.term, strict: "1",
        reactionsEnabled: "0", emitMetadata: "0", inputPosition: "bottom",
        theme: theme(), lang: "en"
      });
      talk.appendChild(script);
    };
    let loaded = false;
    const open = function (now) {
      inside.hidden = !now;
      button.textContent = now ? "Hide" : "Show";
      button.setAttribute("aria-expanded", String(now));
      if (now && !loaded) {
        loaded = true;
        load();
      }
    };
    button.type = "button";
    button.className = "btn";
    button.addEventListener("click", function () { open(inside.hidden); });
    link.replaceWith(button);
    shown.push(function () {
      const frame = talk.querySelector("iframe.giscus-frame");
      if (frame) {
        frame.contentWindow.postMessage({ giscus: { setConfig: { theme: theme() } } }, giscus);
      }
    });
    const back = new URLSearchParams(location.search).has("giscus");
    open(back || location.hash === "#comments");
    if (back) { talk.scrollIntoView(); }
    window.addEventListener("hashchange", function () {
      if (location.hash === "#comments") { open(true); }
    });
  }

  // Copy buttons: one for each command box (<div class="cmd"><pre>...</pre></div>).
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
    const button = document.createElement("button");
    button.type = "button";
    button.textContent = words.copy;
    button.addEventListener("click", function () {
      copyText(pre.textContent.replace(/\n+$/, "") + "\n", function () {
        button.textContent = words.copied;
        setTimeout(function () { button.textContent = words.copy; }, 2000);
      });
    });
    const bar = document.createElement("div");
    bar.className = "cmdbar";
    const label = document.createElement("span");
    label.textContent = box.dataset.title ||
      (pre.textContent.trim().indexOf("\n") >= 0 ? words.commands : words.command);
    bar.appendChild(label);
    bar.appendChild(button);
    box.insertBefore(bar, pre);
  });

  // The screenshot viewer: a link with class "view" opens its picture over the page; a click or
  // Escape closes it. Without the script the link opens the picture itself.
  let viewer = null;
  let opener = null;
  function close() {
    if (viewer) {
      viewer.remove();
      viewer = null;
      document.removeEventListener("keydown", onKey);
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
      viewer.tabIndex = -1;
      const img = document.createElement("img");
      // A link with data-dark, data-gtk and data-gtk-dark has the same picture in the other looks.
      const dark = root.classList.contains("dark");
      const gtk = root.classList.contains("gtk");
      const twin = gtk ? (dark ? link.dataset.gtkDark : link.dataset.gtk) : dark && link.dataset.dark;
      // A picture has two of its pixels for each of the page's, so that it is sharp on every screen.
      img.src = twin || link.getAttribute("href");
      img.srcset = img.src + " 2x";
      const inner = link.querySelector("img");
      img.alt = inner ? inner.alt : "";
      viewer.setAttribute("aria-label", img.alt);
      const caption = document.createElement("p");
      caption.textContent = (link.dataset.caption || "") + " " + words.close;
      viewer.appendChild(img);
      viewer.appendChild(caption);
      viewer.addEventListener("click", close);
      document.body.appendChild(viewer);
      document.addEventListener("keydown", onKey);
      viewer.focus();
    });
  });
})();
