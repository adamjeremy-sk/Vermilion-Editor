/** A comment with a @param {string} name */
import { one } from './one.js';
const pattern = /[a-z/]+\/(\d*)/gi, half = 1 / 2 / 3;
export default class Box extends Array {
    static #hidden = 0xffn;
    async *items(first = `text ${first + `inner ${1}`} end`) {
        // one line
        for (const item of this) if (item?.name ?? null) yield item.name.length;
    }
}
let object = { key: 'it\'s', "other": undefined, [half]: true, method() { return this; } };
