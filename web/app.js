'use strict';
const body = document.body;
let pointerFrame = 0;
window.addEventListener('pointermove', event => {
  if (window.matchMedia('(prefers-reduced-motion: reduce)').matches || pointerFrame) return;
  pointerFrame = requestAnimationFrame(() => {
    body.style.setProperty('--cursor-x', event.clientX + 'px');
    body.style.setProperty('--cursor-y', event.clientY + 'px');
    pointerFrame = 0;
  });
}, {passive: true});

const weather = document.querySelector('#weatherPreview');
const gallery = document.querySelector('#galleryPreview');
const preview = document.querySelector('#previewImage');
const weatherButton = document.querySelector('#showWeather');
const galleryButton = document.querySelector('#showGallery');
const artGrid = document.querySelector('#galleryGrid');
let items = [];
let photoIndex = -1;

function selectPhoto(index, scroll = false) {
  if (!items.length) return;
  photoIndex = (index + items.length) % items.length;
  gallery.hidden = false;
  weather.hidden = true;
  preview.src = items[photoIndex].preview;
  preview.alt = items[photoIndex].title + ' converted to 1-bit';
  weatherButton.classList.remove('selected');
  galleryButton.classList.add('selected');
  artGrid.querySelectorAll('.art-card').forEach((card, i) => {
    card.classList.toggle('selected', i === photoIndex);
    card.setAttribute('aria-pressed', String(i === photoIndex));
  });
  if (scroll) document.querySelector('#home').scrollIntoView({behavior:'smooth'});
}
weatherButton.addEventListener('click', () => {
  gallery.hidden = true; weather.hidden = false;
  weatherButton.classList.add('selected');
  galleryButton.classList.remove('selected');
  artGrid.querySelectorAll('.art-card').forEach(card => {
    card.classList.remove('selected'); card.setAttribute('aria-pressed', 'false');
  });
});
galleryButton.addEventListener('click', () => selectPhoto(photoIndex + 1));

async function loadGallery() {
  const response = await fetch('gallery.json', {cache:'no-cache'});
  if (!response.ok) throw Error('Gallery metadata is missing');
  items = await response.json();
  if (!Array.isArray(items) || items.length !== 10) throw Error('Gallery needs ten licensed photographs');
  for (const [index, item] of items.entries()) {
    const wrapper = document.createElement('div'); wrapper.className = 'art-wrap';
    const button = document.createElement('button');
    button.className = 'art-card'; button.type = 'button';
    button.setAttribute('aria-label', 'Preview ' + item.title);
    button.setAttribute('aria-pressed', 'false');
    const img = document.createElement('img');
    img.src = item.preview; img.alt = item.title + ' in 1-bit monochrome';
    img.loading = 'lazy'; img.width = 792; img.height = 272;
    const caption = document.createElement('span'); caption.className = 'art-text';
    const name = document.createElement('b'); name.textContent = item.title;
    const count = document.createElement('small'); count.textContent = String(index+1).padStart(2,'0') + ' / 10';
    caption.append(name,count); button.append(img,caption);
    button.addEventListener('click', () => selectPhoto(index,true));
    const source = document.createElement('a'); source.className = 'photo-credit';
    source.href = item.page; source.target = '_blank'; source.rel = 'noopener noreferrer';
    source.textContent = 'Source: ' + item.author + ' / ' + (item.license || 'free-use license') + ' ↗';
    wrapper.append(button,source); artGrid.append(wrapper);
  }
}
loadGallery().catch(error => {
  const text = document.createElement('p');
  text.textContent = 'The gallery is prepared during the Cloudflare Pages build: ' + error.message;
  artGrid.append(text);
});

const menu = document.querySelector('#menuToggle');
menu.addEventListener('click', () => {
  const nav = document.querySelector('.navlinks');
  const open = nav.classList.toggle('open');
  menu.setAttribute('aria-expanded', String(open));
});
document.querySelectorAll('.navlinks a').forEach(link => link.addEventListener('click', () => {
  document.querySelector('.navlinks').classList.remove('open');
  menu.setAttribute('aria-expanded','false');
}));

(async () => {
  const manifests = ['manifest-station.json', 'manifest-node.json'];
  const results = await Promise.all(manifests.map(async url => {
    try {
      const response = await fetch(url, {cache:'no-store'});
      if (!response.ok) return false;
      const data = await response.json();
      return Array.isArray(data.builds) && data.builds.length > 0;
    } catch { return false; }
  }));
  const status = document.querySelector('#buildStatus');
  if (!results.every(Boolean)) {
    status.textContent = 'Firmware packages are not deployed yet. Cloudflare builds them from the repository.';
    document.querySelectorAll('esp-web-install-button').forEach(button => {
      button.style.opacity = '.4'; button.style.pointerEvents = 'none';
    });
  } else {
    status.textContent = 'USB installers are available for ESP32-S3 and ESP32-C3. Each installer offers one Erase device checkbox: leave it clear to preserve settings, or select it for a clean installation.';
  }
})();
