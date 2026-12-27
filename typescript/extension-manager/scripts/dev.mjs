import { spawnSync } from "child_process";

const notifyDurios = () => {
	spawnSync("durios", ["durios://internal/restart-extension-runtime"]);
};

import "./build.mjs";

notifyDurios();
