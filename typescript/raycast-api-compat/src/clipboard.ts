import * as durios from '@vicinae/api';
import * as raycast from '@raycast/api';

export namespace Clipboard {
	export const copy: typeof raycast.Clipboard.copy = (content, opts) => {
		return durios.Clipboard.copy(content, {
			concealed: opts?.concealed || opts?.transient,
			...opts
		});
	}

	export const paste: typeof raycast.Clipboard.paste = durios.Clipboard.paste;
	export const read: typeof raycast.Clipboard.read = durios.Clipboard.read;
	export const readText: typeof raycast.Clipboard.readText = durios.Clipboard.readText;
	export const clear: typeof raycast.Clipboard.clear = durios.Clipboard.clear;
};

