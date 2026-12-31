// Old installer bookmarks and printed links stay usable. Never forward a
// query string, fragment credentials or an arbitrary redirect target.
const pageLang = document.documentElement.lang;
const query = pageLang === "ca" ? "" : "?lang=" + pageLang;
function route() {
  const hash = location.hash;
  if (["#install-panel", "#actualitza", "#config", "#help"].includes(hash)) {
    location.replace("install.html" + query + hash);
  } else if (["#gestiona", "#bluetooth", "#usb", "#wifi-panel", "#update"].includes(hash)) {
    location.replace("Mica-Web.html" + query + (hash === "#gestiona" ? "" : hash));
  }
}
route();
addEventListener("hashchange", route);

const options = [...document.querySelectorAll(".selector button")];
const faces = [...document.querySelectorAll(".glass img")];
const caption = document.querySelector("figcaption");
const live = caption.querySelector("[role=status]");
function select(index) {
  faces.forEach((face, i) => { face.hidden = i !== index; });
  options.forEach((option, i) => option.setAttribute("aria-pressed", String(i === index)));
  live.textContent = faces[index].alt;
}
options.forEach((button, index) => {
  button.onclick = () => select(index);
  button.onkeydown = event => {
    const next = {ArrowLeft: index - 1, ArrowRight: index + 1, Home: 0, End: options.length - 1};
    if (!Object.hasOwn(next, event.key)) return;
    event.preventDefault();
    const i = (next[event.key] + options.length) % options.length;
    select(i);
    options[i].focus();
  };
});
caption.hidden = false;
const glass = document.querySelector(".glass");
let start;
glass.onpointerdown = event => { start = event.clientX; };
glass.onpointercancel = () => { start = undefined; };
glass.onpointerup = event => {
  const distance = event.clientX - start;
  start = undefined;
  if (Math.abs(distance) >= 32) {
    const here = faces.findIndex(face => !face.hidden);
    select((here + (distance < 0 ? 1 : -1) + faces.length) % faces.length);
  }
};
