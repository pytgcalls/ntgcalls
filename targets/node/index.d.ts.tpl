@typemap Vector<*> = *[]
@typemap long = bigint
@typemap ulong = bigint
@typemap int = number
@typemap uint = number
@typemap int8 = number
@typemap uint8 = number
@typemap int16 = number
@typemap uint16 = number
@typemap bool = boolean
@typemap double = number
@typemap string = string
@typemap bytes = Uint8Array
@typemap Void = void
@typemap media.* = *
@typemap models.* = *
@typemap p2p.* = *
@typemap e2e.* = *
@typemap instances.* = *
@typemap wrtc.* = *
@typemap webrtc.* = *
@typemap * = *
@out @{config.self_dir}/index.d.ts
@for e in enums
@if e.emit
export enum @{e.name} {
@for mem in e.members
    @{mem.disp},
@end
}

@end
@end
export enum LogLevel {
    DEBUG = 1,
    INFO = 2,
    WARNING = 4,
    ERROR = 8,
    SILENT = 16,
}

export function setLogLevel(level: LogLevel): void;

@for s in structs
export interface @{s.name} {
@for f in s.fields
@if f.intenum
    @{f.name|camel}: number;
@else
@if f.optional
    @{f.name|camel}?: @{f.type|type};
@else
    @{f.name|camel}: @{f.type|type};
@end
@end
@end
}

@end
@for u in unions
export type @{u.name} =
@for a in u.alts
    | ({ type: '@{a.tag|snake|camel}' } & @{a.name})
@end
    ;

@end
@for c in classes
export class @{c.name} {
    constructor();
@for m in c.methods
@if m.iscb
@else
@if m.static
    static @{m.name|camel}(
@else
    @{m.name|camel}(
@end
@for p in m.params
@if p.trailing
        @{p.name|camel}?: @{p.type|type} | null@{p.sep}
@else
@if p.optional
        @{p.name|camel}: @{p.type|type} | null@{p.sep}
@else
        @{p.name|camel}: @{p.type|type}@{p.sep}
@end
@end
@end
@if m.async
@if m.retmap
    ): Promise<Map<@{m.retmapkey|type}, @{m.retmapval|type}>>;
@else
    ): Promise<@{m.ret|type}>;
@end
@else
@if m.isvoid
    ): void;
@else
    ): @{m.ret|type};
@end
@end
@end
@end
@for cb in callbacks
    @{cb.method|camel}(callback: (
@for a in cb.cbargs
        @{a.name|camel}: @{a.type|type}@{a.sep}
@end
    ) => void): void;
@end
}

@end
