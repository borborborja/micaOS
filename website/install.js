const mark = new Image(42, 42);
site?.apply();
mark.alt = "";
mark.src = "mica.svg";
document.querySelector(".brand svg").replaceWith(mark);
if (site) {
  document.getElementById("face").src = "start-" + site.language + ".png";
  // The installer writes these read-only labels asynchronously.
  const label = id => {
    const node = document.getElementById(id);
    const translate = () => {
      const current = node.textContent;
      const next = current.replace(/^Versió /, site.text("Versió") + " ");
      const translated = site.text(next);
      if (current !== translated) node.textContent = translated;
    };
    new MutationObserver(translate).observe(node, {childList:true});
    translate();
  };
  label("version");
  label("status");
  label("releaseSource");
  label("releaseKind");
  label("updateStatus");
  // Let the installer decide if leaving is safe (e.g. unfinished writes
  // or an unsaved network). Localise only the navigation it actually starts.
  const manager = new URL("Mica-Web.html", location.href);
  window.navigation?.addEventListener("navigate", event => {
    if (!event.cancelable || event.navigationType !== "push" ||
        event.destination.url !== manager.href) return;
    event.preventDefault();
    location.assign(manager.href + "?lang=" + site.language);
  });
}
