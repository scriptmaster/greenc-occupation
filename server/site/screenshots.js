for (const gallery of document.querySelectorAll("[data-screenshot-gallery]")) {
    const slides = Array.from(gallery.querySelectorAll("[data-slide]"));
    const labels = Array.from(gallery.querySelectorAll("[data-slide-index]"));
    const controls = gallery.querySelector("[data-slide-controls]");
    const status = gallery.querySelector("[data-slide-status]");
    if (slides.length < 2 || labels.length !== slides.length) continue;

    let current = 0;
    function select(index, announce = true) {
        current = (index + slides.length) % slides.length;
        slides.forEach((slide, i) => { slide.hidden = i !== current; });
        labels.forEach((button, i) => {
            if (i === current) button.setAttribute("aria-current", "true");
            else button.removeAttribute("aria-current");
        });
        if (announce) status.textContent = slides[current].querySelector("figcaption").textContent;
    }

    controls.addEventListener("click", event => {
        const button = event.target.closest("button");
        if (!button || !controls.contains(button)) return;
        if (button.hasAttribute("data-slide-index")) select(Number(button.dataset.slideIndex));
        else if (button.hasAttribute("data-slide-step")) select(current + Number(button.dataset.slideStep));
    });
    controls.addEventListener("keydown", event => {
        if (event.altKey || event.ctrlKey || event.metaKey) return;
        const step = event.key === "ArrowLeft" ? -1 : event.key === "ArrowRight" ? 1 : 0;
        if (!step) return;
        event.preventDefault();
        select(current + step);
        labels[current].focus();
    });
    select(0, false);
    controls.hidden = false;
}
