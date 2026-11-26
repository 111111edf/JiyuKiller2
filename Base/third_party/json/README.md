# nlohmann/json 3.12.0

Vendored from `third_party/json-3.12.0-raw/single_include/nlohmann`:

- `nlohmann/json.hpp` - single-header JSON library;
- `nlohmann/json_fwd.hpp` - forward declarations;
- `LICENSE.MIT` - upstream MIT license.

Only the single-header distribution is compiled / included. The pristine
`json-3.12.0-raw` tree remains as the original reference (tests, docs, cmake,
multi-header `include/` layout).

`Base/util/json_util.*` wraps this library; callers should use `nbase::JsonValue`
instead of including nlohmann headers directly, so the third-party type does not
leak into the public API.
