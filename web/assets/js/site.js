// Comportamiento común: barra de navegación, menú móvil, entradas al hacer scroll y contadores.
(function () {
  document.documentElement.classList.add("js");
  const reduce = matchMedia("(prefers-reduced-motion: reduce)").matches;

  const nav = document.querySelector(".nav");
  const top = document.querySelector("[data-nav-sentinel]");
  if (nav && top && !nav.classList.contains("always")) {
    new IntersectionObserver(([e]) => nav.classList.toggle("solid", !e.isIntersecting), { rootMargin: "-64px 0px 0px 0px" }).observe(top);
  }
  const btn = document.querySelector(".menu-btn");
  if (btn) btn.addEventListener("click", () => { const o = nav.classList.toggle("open"); btn.setAttribute("aria-expanded", String(o)); btn.textContent = o ? "Cerrar" : "Menú"; });

  const els = document.querySelectorAll(".rv");
  if (reduce || !("IntersectionObserver" in window)) els.forEach((el) => el.classList.add("in"));
  else {
    const io = new IntersectionObserver((list) => list.forEach((e) => { if (e.isIntersecting) { e.target.classList.add("in"); io.unobserve(e.target); } }), { rootMargin: "0px 0px -8% 0px" });
    els.forEach((el) => io.observe(el));
  }

  // Contadores: <span class="n" data-to="54.4" data-dec="1">
  const fmt = (v, d) => v.toLocaleString("es-ES", { minimumFractionDigits: d, maximumFractionDigits: d });
  document.querySelectorAll("[data-to]").forEach((el) => {
    const to = parseFloat(el.dataset.to), d = +(el.dataset.dec || 0), unit = el.querySelector("small");
    const set = (v) => { el.firstChild.nodeValue = fmt(v, d); };
    if (!el.firstChild || el.firstChild.nodeType !== 3) el.prepend(document.createTextNode(""));
    if (reduce) { set(to); return; }
    set(0);
    const io = new IntersectionObserver(([e]) => {
      if (!e.isIntersecting) return; io.disconnect();
      const t0 = performance.now(), dur = 1400;
      const step = (now) => { const k = Math.min(1, (now - t0) / dur), ease = 1 - Math.pow(1 - k, 4); set(to * ease); if (k < 1) requestAnimationFrame(step); };
      requestAnimationFrame(step);
    }, { threshold: 0.6 });
    io.observe(el);
    void unit;
  });
})();
