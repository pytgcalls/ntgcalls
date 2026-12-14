@if m.static
@if m.isvoid
@if m.params
@else
    void
@end
@end
@else
@if m.isvoid
@if m.params
    ntg_instance* handle,
@else
    ntg_instance* handle
@end
@else
    ntg_instance* handle,
@end
@end
@if m.isvoid
@for p in m.params
@if p.bytes
    const uint8_t* @{p.name|snake}, size_t @{p.name|snake}_len@{p.sep}
@else
@if p.string
    const char* @{p.name|snake}@{p.sep}
@else
@if p.vector
    const @{p.type|type|snake}* @{p.name|snake}, size_t @{p.name|snake}_len@{p.sep}
@else
@if p.optional
    const @{p.type|type|snake}* @{p.name|snake}@{p.sep}
@else
    @{p.type|type|snake} @{p.name|snake}@{p.sep}
@end
@end
@end
@end
@end
@else
@for p in m.params
@if p.bytes
    const uint8_t* @{p.name|snake}, size_t @{p.name|snake}_len,
@else
@if p.string
    const char* @{p.name|snake},
@else
@if p.vector
    const @{p.type|type|snake}* @{p.name|snake}, size_t @{p.name|snake}_len,
@else
@if p.optional
    const @{p.type|type|snake}* @{p.name|snake},
@else
    @{p.type|type|snake} @{p.name|snake},
@end
@end
@end
@end
@end
@if m.retstring
    char** out
@else
@if m.retbytes
    uint8_t** out, size_t* out_len
@else
@if m.retvector
    @{m.ret|type|snake}** out, size_t* out_len
@else
@if m.retmap
    @{m.retmapval|type|snake}_entry** out, size_t* out_len
@else
    @{m.ret|type|snake}* out
@end
@end
@end
@end
@end
