# pp.h

A single-header C99 implementation of Philip Wadler's
["A Prettier Printer"](https://homepages.inf.ed.ac.uk/wadler/papers/prettier/prettier.pdf)
algorithm with some extensions.

## Getting started

```c
#define PP_IMPLEMENTATION
#include "pp.h"

#include <stdio.h>
#include <stdlib.h>

int main(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_group(arena,
        pp_concats(arena,
            pp_text(arena, "hello"),
            pp_line(arena),
            pp_text(arena, "world")
        )
    );

    char *out = pp_render(doc, 40);
    printf("%s\n", out); /* "hello world" */
    PP_FREE(out);

    out = pp_render(doc, 5);
    printf("%s\n", out); /* "hello\nworld" */
    PP_FREE(out);

    pp_arena_free(arena);
    return 0;
}
```

### Options

```c
#define PP_MALLOC(sz)       my_malloc(sz)       /* default: malloc() */
#define PP_REALLOC(ptr, sz) my_realloc(ptr, sz) /* default: realloc() */
#define PP_FREE(ptr)        my_free(ptr)        /* default: free() */
#define PP_STATIC                               /* make all functions static */
#define PP_IMPLEMENTATION                       /* include implmentation in this TU */
#include "pp.h"
```

## Development

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -DPP_SANITIZERS=OFF
cmake --build build
cmake --build build --target test
cmake --build build --target bench
cmake --build build --target docs
```

### Contributing

Bug reports and pull requests are welcome on GitHub at https://github.com/kddnewton/pp.

### License

The project is available as open source under the terms of the [MIT License](http://opensource.org/licenses/MIT).
