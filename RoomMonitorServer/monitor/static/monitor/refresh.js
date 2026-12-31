// Replaces the current values every 15 seconds without reloading the page.
const live = document.getElementById("live");
const offline = document.getElementById("offline");

async function refresh() {
  if (document.hidden) return;
  try {
    const response = await fetch(live.dataset.refresh, { cache: "no-store" });
    if (!response.ok) throw new Error(response.status);
    const html = await response.text();
    const focused = live.contains(document.activeElement) && document.activeElement.getAttribute("href");
    live.innerHTML = html;   // our own page, escaped by Django
    if (focused) live.querySelector(`[href="${focused}"]`)?.focus();
    offline.hidden = true;
  } catch {
    offline.hidden = false;
  }
}
setInterval(refresh, 15000);
document.addEventListener("visibilitychange", refresh);
