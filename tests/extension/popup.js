(async () => {
    try {
        const tabs = await chrome.tabs.query({});
        document.title = "Tabs returned: " + tabs.length;
    } catch (error) {
        document.title = "Tab query failed: " + error.message;
    }
})();
