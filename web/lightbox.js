// Opens a.zoom links, the Home view's close-ups, in a dialog over the page.
// Without this script the links still open the picture on its own.
const box = document.getElementById("lightbox");
const image = document.getElementById("lightbox-image");
const caption = document.getElementById("lightbox-caption");

for (const link of document.querySelectorAll("a.zoom")) {
  link.addEventListener("click", (event) => {
    event.preventDefault();
    const figure = link.closest("figure");
    image.src = link.href;
    image.alt = link.querySelector("img")?.alt ?? "";
    caption.textContent = figure?.querySelector("figcaption")?.textContent ?? "";
    box.showModal();
  });
}

// A click anywhere closes it, picture included.
box.addEventListener("click", () => box.close());
box.addEventListener("close", () => image.removeAttribute("src"));
