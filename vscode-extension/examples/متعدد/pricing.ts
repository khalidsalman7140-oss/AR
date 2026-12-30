// TypeScript: الخصومات بأنواع محددة
interface Item { qty: number; price: number }
exports.discount = (items: Item[]): number => items.reduce((n: number, i: Item) => n + i.qty, 0) > 10 ? 5 : 0;
exports.echo = (v: unknown): unknown => v;
