// Shows the Home, Programming or Docs view from the address's #hash. Changing the
// hash does not reload the page, so the pager stays connected. Docs sections are
// #docs-<name>, which opens Docs at that section. Anything else shows Home.
const views = document.querySelectorAll("main > [data-view]");
const tabs = document.querySelectorAll(".topbar a[data-view]");
const titles = { home: "ESPAGER32", programming: "Programming · ESPAGER32", docs: "Docs · ESPAGER32" };
let shown = null;

function route() {
  const hash = decodeURIComponent(location.hash.slice(1));
  const view = hash === "programming" || hash === "program" ? "programming"
    : hash === "docs" || hash.startsWith("docs-") ? "docs" : "home";
  for (const element of views) element.hidden = element.dataset.view !== view;
  for (const tab of tabs) {
    if (tab.dataset.view === view) tab.setAttribute("aria-current", "page");
    else tab.removeAttribute("aria-current");
  }
  document.title = titles[view];
  const section = hash.startsWith("docs-") && document.getElementById(hash);
  if (section) section.scrollIntoView();
  else if (view !== shown) window.scrollTo(0, 0);
  shown = view;
}

window.addEventListener("hashchange", route);
route();
