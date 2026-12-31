// Initial UI only. Never reinterpret names, messages, credentials, imported
// descriptions or any other text that arrives later from a device or file.
(() => {
  const language = new URLSearchParams(location.search).get("lang");
  if (language !== "en" && language !== "es") return null;
  const labels = /*LABELS*/{};
  const index = language === "es" ? 0 : 1;
  const text = value => Object.hasOwn(labels, value) ? labels[value][index] : value;
  function apply() {
    document.documentElement.lang = language;
    document.title = text(document.title);
    const walker = document.createTreeWalker(document.body, NodeFilter.SHOW_TEXT);
    while (walker.nextNode()) {
      const node = walker.currentNode;
      if (node.parentElement.closest("script,style,textarea,code,[contenteditable]")) continue;
      const clean = node.data.trim();
      if (!clean || !Object.hasOwn(labels, clean)) continue;
      const el = node.parentElement;
      if (el.matches("option:not([value])")) el.value = el.textContent;
      node.data = node.data.replace(clean, () => text(clean));
    }
    for (const attr of ["aria-label","placeholder","title","alt"]) {
      for (const el of document.querySelectorAll("[" + attr + "]")) {
        const old = el.getAttribute(attr);
        if (Object.hasOwn(labels, old)) el.setAttribute(attr, text(old));
      }
    }
    for (const link of document.querySelectorAll("a[href]")) {
      if (link.origin !== location.origin) continue;
      if (link.getAttribute("href") === "index.html") link.href = language + ".html";
      if (/\/(?:install|Mica-Web|Prova-micaOS)\.html$/.test(link.pathname) && !link.search &&
          !link.getAttribute("href").startsWith("#")) link.search = "?lang=" + language;
    }
  }
  return {text, apply, language};
})()
