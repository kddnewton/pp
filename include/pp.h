/*
 * pp.h — A Prettier Printer (Wadler, 2003) in C99
 */

#ifndef PP_H
#define PP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opaque document handle. */
typedef struct pp_doc pp_doc;

/* Arena for all document allocations. */
typedef struct pp_arena pp_arena;

/*
 * Arena lifetime
 */
pp_arena *pp_arena_create(void);
void      pp_arena_destroy(pp_arena *arena);
void      pp_arena_reset(pp_arena *arena);   /* reuse memory without freeing */

/*
 * Document constructors  (all allocations come from the arena)
 *
 * These mirror the combinators in Wadler's paper:
 *   nil, text, line, nest, concat (<>), group
 * plus a few convenience helpers.
 */

/* The empty document. */
pp_doc *pp_nil(pp_arena *arena);

/* A literal string (borrowed — must outlive the document tree). */
pp_doc *pp_text(pp_arena *arena, const char *str);

/* A literal string with explicit length (borrowed — must outlive the
   document tree; allows embedded NULs). */
pp_doc *pp_text_len(pp_arena *arena, const char *str, size_t len);

/* A line break; when flattened by group(), becomes a single space. */
pp_doc *pp_line(pp_arena *arena);

/* A line break that is never flattened (always breaks, even inside group). */
pp_doc *pp_hardline(pp_arena *arena);

/* A line break that becomes empty when flattened. */
pp_doc *pp_softline(pp_arena *arena);

/* Nest (increase indentation by `indent` for all lines in `doc`). */
pp_doc *pp_nest(pp_arena *arena, int indent, pp_doc *doc);

/* Force indentation to column 0 for all lines in `doc`.
   Useful for content that must start at the beginning of the line
   regardless of nesting (e.g., Ruby embdocs: =begin/=end).
   Example:
     dedent(hardline <> "=begin" <> hardline <> "comment" <> hardline <> "=end")
   Inside a class at indent 4, the hardlines emit '\n' with no spaces. */
pp_doc *pp_dedent(pp_arena *arena, pp_doc *doc);

/* Concatenation:  left <> right */
pp_doc *pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right);

/* Concatenate an array of documents. */
pp_doc *pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count);

/* Group: try to flatten `doc` onto one line; break if it doesn't fit. */
pp_doc *pp_group(pp_arena *arena, pp_doc *doc);

/* Choose between two documents based on the enclosing group's mode.
   When the group flattens:  render `flat_doc`.
   When the group breaks:    render `break_doc`.
   Example (Ruby modifier-if):
     group(alt(text("a if 1"),
               concat(text("if 1"), nest(2, concat(line, text("a"))),
                      line, text("end")))))  */
pp_doc *pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc);

/*
 * Convenience combinators
 */

/* Concatenate two docs with a separator in between. */
pp_doc *pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right);

/* Fold a list of documents with a separator between each pair. */
pp_doc *pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count);

/* Surround: open <> nest(indent, line <> body) <> line <> close */
pp_doc *pp_surround(pp_arena *arena, int indent,
                    pp_doc *open, pp_doc *body, pp_doc *close);

/*
 * Rendering
 */

/* Render to a malloc'd NUL-terminated string. Caller must free(). */
char *pp_render(pp_doc *doc, uint32_t width);

/* Render into a caller-supplied buffer.  Returns bytes written (excluding
   NUL), or the required size (excluding NUL) if buf is NULL or too small. */
size_t pp_render_to(pp_doc *doc, uint32_t width, char *buf, size_t bufsize);

#ifdef __cplusplus
}
#endif

#endif /* PP_H */
