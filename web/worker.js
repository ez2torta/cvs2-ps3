// Runs the build off the page's thread: gets the user's File objects, sends progress and the finished image back.
import { build, fileSource } from "./rombuild.js";

let last = "";
onmessage = async (e) => {
    try {
        const r = await build(e.data.files.map(fileSource), (stage, f) => {
            const key = stage + Math.floor(f * 100);
            if (key !== last) { last = key; postMessage({ type: "progress", stage, f }); }
        });
        postMessage({ type: "done", sha1: r.sha1, already: r.already, image: r.image }, [r.image.buffer]);
    } catch (err) {
        postMessage({ type: "error", code: err.code || "internal", arg: err.arg !== undefined ? String(err.arg) : String(err.message || err) });
    }
};
