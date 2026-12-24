// Sets the saved theme before anything is drawn, so the page never flashes the wrong colours. The settings are only read
// for real once the engine runs, and that is too late for this.
//
// Not a module, because browsers wait with those until the whole page is there.
(() => {
    const LOOKS = { theme: ['LIGHT', 'DARK'], list_scroll: ['PAGE'] };      // the page is sent with the other ones
    try {
        const { settings } = JSON.parse(localStorage.getItem('damage-optimiser-settings'));
        const { dataset } = document.documentElement;
        if (LOOKS.theme.includes(settings.theme)) dataset.theme = settings.theme.toLowerCase();
        if (LOOKS.list_scroll.includes(settings.list_scroll)) dataset.scroll = settings.list_scroll.toLowerCase();
    } catch { /* nothing was saved, or it cannot be read */ }
})();
