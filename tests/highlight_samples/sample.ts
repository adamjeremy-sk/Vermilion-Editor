interface Shape<T extends object = {}> {
    readonly name: string;
    area?(scale: number): Promise<T[]>;
}
type Key = keyof Shape | "one" | `a${string}`;
enum Colour { Red = 1, Green }
export abstract class Square implements Shape {
    constructor(private side: number, public name = "square") { super(); }
    get size(): number { return <number>this.side as any; }
}
declare module "other" { let value: unknown; }
