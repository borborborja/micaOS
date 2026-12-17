// Both documents are bundled at build time. Directory contents, files from
// the user, and the URL never contribute markup or scripts.
if (location.hash === "#gestiona") {
  const view = document.importNode(document.getElementById("micaManager").content, true);
  document.head.querySelector("style").remove();
  document.querySelector('meta[name="color-scheme"]').content = "dark";
  document.body.replaceChildren(view);
} else {
  document.getElementById("micaManager").remove();
  /*FLASH*/
}
