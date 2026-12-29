// The purple star at everything nobody has checked in game yet
import { make } from './dom.mjs';
import { store } from './store.mjs';
import { t } from './text.mjs';

export const star = () => make('i', { className: 'unverified', title: t('form.unverified'), role: 'img', ariaLabel: t('form.unverified') });
export const starOf = (setting) => (store.limits.unverified.includes(setting) ? [star()] : []);
