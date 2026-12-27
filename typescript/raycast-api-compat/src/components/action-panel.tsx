import * as durios from '@vicinae/api';

// older versions of the Raycast API had ActionPanel.Item
export const ActionPanel = Object.assign(durios.ActionPanel, {
	Item: durios.Action
})
