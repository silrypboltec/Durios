import type { Environment } from "@vicinae/api";

export type Global = typeof globalThis & {
	durios: {
		environ: Environment;
		preferences: any;
	};
};

(globalThis as Global).durios = {
	environ: {} as any,
	preferences: {} as any,
};
