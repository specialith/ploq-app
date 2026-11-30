// Ploq's web editor: the page glue (served as /web/<version>/editor.js; the page itself is
// /compose/p_<id>, a small shell from the server's src/editor.js with #status and #screen).
// Loads the app from this file's own folder; the app then signs in with the site's cookie,
// joins the score's room and gets the score from it (src/collab, Q_OS_WASM).
import createMuApi from "./distr/muapi.js";

const base = new URL("./", import.meta.url).href; // /web/<version>/
const status = document.getElementById("status");
const screen = document.getElementById("screen");

// The loading screen: the Ploq mark, what's happening, a moving bar. The page (server's src/editor.js)
// already has it so it shows before this script arrives; an older page has only text, so make it here.
if (!status.querySelector(".what")) {
    status.textContent = "";
    for (const [cls, text] of [["mark", ""], ["what", "Opening your score"], ["bar", ""], ["detail", "Downloading Ploq…"]]) {
        status.append(Object.assign(document.createElement("div"), { className: cls, textContent: text }));
    }
}
const what = status.querySelector(".what");
const detail = status.querySelector(".detail");

const stage = (text) => { detail.textContent = text; };

// A message that ends the loading (an error): no bar, a way back.
const say = (text) => {
    status.classList.add("failed");
    what.textContent = text;
    detail.textContent = "";
    const back = Object.assign(document.createElement("a"), { href: "/scores", textContent: "Back to your scores" });
    detail.append(back);
    status.hidden = false;
    screen.style.display = "none";
};

// The app's code (about 21 MB, compressed) is the long part on a first visit; it's cached after that.
try {
    new PerformanceObserver((list) => {
        if (list.getEntries().some((e) => /MuseScoreStudio\.wasm$/.test(e.name))) stage("Starting Ploq…");
    }).observe({ type: "resource", buffered: true });
} catch { /* old browsers: the text just stays */ }

const loadScript = (src) => new Promise((resolve, reject) => {
    const s = document.createElement("script");
    s.src = src;
    s.onload = resolve;
    s.onerror = () => reject(new Error(`couldn't load ${src}`));
    document.head.appendChild(s);
});

try {
    await loadScript(`${base}MuseScoreStudio.js`); // defines MuseScoreStudio_entry
    stage("Downloading Ploq…");
    window.muapi = await createMuApi({
        screen,
        // The app's files are next to this script, not under /compose/.
        locateFile: (file) => `${base}${file}`,
        noAudio: true, // no playback in the web editor yet
        onLoaded: () => {
            status.hidden = true; // the app shows the score as soon as it has joined the room
            screen.style.display = "block";
        },
        onExit: (exit) => say(`Ploq stopped${exit && exit.text ? `: ${exit.text}` : ""}. Reload the page to open the score again.`),
    });
    // No playback in the web editor yet: audio is not started (and no sound font is loaded).
} catch (e) {
    console.error(e);
    say(`Couldn't start Ploq: ${e.message}`);
}
