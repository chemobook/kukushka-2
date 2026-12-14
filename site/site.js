const installerStatus = document.querySelector("#installer-status");

if (!window.isSecureContext || !("serial" in navigator)) {
  installerStatus.textContent = "Open this HTTPS page in desktop Chrome or Edge to install over USB.";
} else {
  try {
    await import("./vendor/esp-web-tools/install-button.js");
    installerStatus.hidden = true;
  } catch (error) {
    console.error("USB installer could not load", error);
    installerStatus.textContent = "The USB installer did not load. Reload this page or use the USB package.";
  }
}

const galleryControls = document.querySelector(".gallery-controls");
const screenshot = document.querySelector("#screenshot");
const screenshotLink = document.querySelector("#screenshot-link");
const caption = document.querySelector("#screenshot-caption");
const original = document.querySelector("#screenshot-original");

galleryControls.addEventListener("click", (event) => {
  const button = event.target.closest("button[data-image]");
  if (!button || button.getAttribute("aria-pressed") === "true") return;
  galleryControls.querySelector('[aria-pressed="true"]').setAttribute("aria-pressed", "false");
  button.setAttribute("aria-pressed", "true");
  const source = "./screens/" + button.dataset.image + ".png";
  screenshot.removeAttribute("width");
  screenshot.removeAttribute("height");
  screenshot.src = source;
  screenshot.alt = button.dataset.caption;
  screenshotLink.href = source;
  original.href = source;
  caption.textContent = button.dataset.caption;
});
