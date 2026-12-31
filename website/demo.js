const brand = document.querySelector("header .brand");
const home = document.createElement("a");
home.href = "index.html";
home.setAttribute("aria-label","Torna a micaOS");
home.className = brand.className;
home.style.cssText = "color:inherit;text-decoration:none";
home.append(...brand.childNodes);
brand.replaceWith(home);
document.querySelector(".shelfTitle > h3")?.setAttribute("aria-level","2");

// Wait for the simulator to initialise before translating sample UI. Later
// user input, imported appointments and custom watch names are left alone.
if (site) {
  const language = document.getElementById("lang");
  const screen = document.getElementById("screen");
  const ready = () => {
    if (!screen.dataset.state) return;
    start.disconnect();
    language.selectedIndex = site.language === "es" ? 1 : 0;
    language.dispatchEvent(new Event("change"));
    site.apply();
    const date = document.getElementById("todayDate");
    const options = {weekday:"long", day:"numeric", month:"long"};
    const now = new Date();
    if (date.textContent === now.toLocaleDateString("ca-ES",options))
      date.textContent = now.toLocaleDateString(site.language, options);
    // The watch writes its gesture tip after each screen change.
    const hints = ["hint","speakLabel","homeSummary"].map(id=>document.getElementById(id));
    const translate = () => {
      for (const el of hints) {
        const label = site.text(el.textContent);
        if (el.textContent !== label) el.textContent = label;
      }
    };
    const status = new MutationObserver(translate);
    for (const el of hints) status.observe(el, {childList:true});
    translate();
    const title = document.getElementById("nowTitle");
    const time = document.getElementById("nowText");
    const example = () => {
      if (title.textContent === "Estudi de so") title.textContent = site.text("Estudi de so");
      if (title.textContent !== site.text("Estudi de so")) return;
      const when = time.textContent.replace(/^D’aquí a (?=\d+ min · )/, site.language === "es" ? "En " : "In ");
      if (when !== time.textContent) time.textContent = when;
    };
    const sample = new MutationObserver(example);
    sample.observe(time,{childList:true});
    sample.observe(title,{childList:true});
    document.addEventListener("input",()=>sample.disconnect(),{once:true});
    example();
  };
  const start = new MutationObserver(ready);
  start.observe(screen, {attributes:true, attributeFilter:["data-state"]});
  ready();
}
