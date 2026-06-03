/*
 * md2html.c — Markdown to HTML5 converter
 * Corg-Labs
 *
 * Supports:
 *   # ## ### headings, **bold**, *italic*, `inline code`,
 *   ```code blocks```, - unordered lists, 1. ordered lists,
 *   > blockquotes, --- horizontal rules, [text](url) links,
 *   blank lines as paragraph breaks
 *
 * Usage:
 *   ./md2html README.md > out.html
 *   cat README.md | ./md2html
 *
 * Compile:
 *   gcc md2html.c -o md2html
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_LINE 4096
#define MAX_OUT  16384

/* ── context state ─────────────────────────────────────────────────────── */
typedef enum {
    CTX_NONE,
    CTX_PARA,
    CTX_UL,
    CTX_OL,
    CTX_BLOCKQUOTE,
    CTX_CODEBLOCK
} Context;

static Context ctx = CTX_NONE;
static int     in_code_block = 0;   /* fenced ``` block */

/* ── HTML escape ────────────────────────────────────────────────────────── */
static void html_escape(const char *s, size_t len, char *out, size_t outsz) {
    size_t j = 0;
    for (size_t i = 0; i < len && j + 8 < outsz; i++) {
        switch (s[i]) {
            case '&':  strcpy(out+j, "&amp;");  j += 5; break;
            case '<':  strcpy(out+j, "&lt;");   j += 4; break;
            case '>':  strcpy(out+j, "&gt;");   j += 4; break;
            case '"':  strcpy(out+j, "&quot;"); j += 6; break;
            default:   out[j++] = s[i]; break;
        }
    }
    out[j] = '\0';
}

/* ── close open block context ───────────────────────────────────────────── */
static void close_context(void) {
    switch (ctx) {
        case CTX_PARA:       printf("</p>\n");         break;
        case CTX_UL:         printf("</ul>\n");        break;
        case CTX_OL:         printf("</ol>\n");        break;
        case CTX_BLOCKQUOTE: printf("</blockquote>\n");break;
        case CTX_CODEBLOCK:  printf("</code></pre>\n");break;
        default: break;
    }
    ctx = CTX_NONE;
}

/* ── inline markup (bold, italic, code, links) ──────────────────────────── */
static void render_inline(const char *s) {
    size_t i = 0, len = strlen(s);
    char esc[MAX_OUT];

    while (i < len) {
        /* inline code */
        if (s[i] == '`') {
            size_t j = i + 1;
            while (j < len && s[j] != '`') j++;
            if (j < len) {
                printf("<code>");
                html_escape(s + i + 1, j - i - 1, esc, sizeof esc);
                printf("%s</code>", esc);
                i = j + 1;
                continue;
            }
        }
        /* bold **...** */
        if (i + 1 < len && s[i] == '*' && s[i+1] == '*') {
            size_t j = i + 2;
            while (j + 1 < len && !(s[j] == '*' && s[j+1] == '*')) j++;
            if (j + 1 < len) {
                printf("<strong>");
                html_escape(s + i + 2, j - i - 2, esc, sizeof esc);
                printf("%s</strong>", esc);
                i = j + 2;
                continue;
            }
        }
        /* italic *...* */
        if (s[i] == '*' && (i == 0 || s[i-1] != '*')) {
            size_t j = i + 1;
            while (j < len && !(s[j] == '*' && (j == 0 || s[j-1] != '*'))) j++;
            if (j < len && s[j] == '*') {
                printf("<em>");
                html_escape(s + i + 1, j - i - 1, esc, sizeof esc);
                printf("%s</em>", esc);
                i = j + 1;
                continue;
            }
        }
        /* link [text](url) */
        if (s[i] == '[') {
            const char *close_bracket = strchr(s + i + 1, ']');
            if (close_bracket && close_bracket[1] == '(') {
                const char *open_paren  = close_bracket + 1;
                const char *close_paren = strchr(open_paren + 1, ')');
                if (close_paren) {
                    size_t text_len = close_bracket - (s + i + 1);
                    size_t url_len  = close_paren - (open_paren + 1);

                    char url_buf[1024] = {0};
                    char text_buf[1024] = {0};
                    if (url_len  < sizeof url_buf - 1)  memcpy(url_buf,  open_paren + 1, url_len);
                    if (text_len < sizeof text_buf - 1) memcpy(text_buf, s + i + 1,      text_len);

                    html_escape(url_buf, url_len, esc, sizeof esc);
                    printf("<a href=\"%s\">", esc);
                    html_escape(text_buf, text_len, esc, sizeof esc);
                    printf("%s</a>", esc);
                    i = (size_t)(close_paren - s) + 1;
                    continue;
                }
            }
        }
        /* plain character */
        char tmp[2] = { s[i], '\0' };
        html_escape(tmp, 1, esc, sizeof esc);
        printf("%s", esc);
        i++;
    }
}

/* ── trim trailing whitespace (in-place) ────────────────────────────────── */
static void rtrim(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ' || s[n-1] == '\t'))
        s[--n] = '\0';
}

/* ── process a single line ──────────────────────────────────────────────── */
static void process_line(char *line) {
    rtrim(line);

    /* ── fenced code block toggle ``` ──────────────────────────────────── */
    if (strncmp(line, "```", 3) == 0) {
        if (!in_code_block) {
            if (ctx == CTX_PARA) { close_context(); }
            const char *lang = line + 3;
            while (*lang == ' ') lang++;
            if (*lang)
                printf("<pre><code class=\"language-%s\">", lang);
            else
                printf("<pre><code>");
            in_code_block = 1;
            ctx = CTX_CODEBLOCK;
        } else {
            printf("</code></pre>\n");
            in_code_block = 0;
            ctx = CTX_NONE;
        }
        return;
    }

    /* raw code block content */
    if (in_code_block) {
        char esc[MAX_OUT];
        html_escape(line, strlen(line), esc, sizeof esc);
        printf("%s\n", esc);
        return;
    }

    /* ── blank line ─────────────────────────────────────────────────────── */
    if (line[0] == '\0') {
        if (ctx == CTX_PARA || ctx == CTX_BLOCKQUOTE)
            close_context();
        return;
    }

    /* ── horizontal rule --- or *** or ___ ──────────────────────────────── */
    {
        int all_same = 1;
        char c = line[0];
        size_t n = strlen(line);
        if ((c == '-' || c == '*' || c == '_') && n >= 3) {
            for (size_t i = 0; i < n; i++) {
                if (line[i] != c && line[i] != ' ') { all_same = 0; break; }
            }
            if (all_same) {
                close_context();
                printf("<hr>\n");
                return;
            }
        }
    }

    /* ── headings # ## ### ──────────────────────────────────────────────── */
    if (line[0] == '#') {
        int level = 0;
        while (line[level] == '#') level++;
        if (level <= 6 && (line[level] == ' ' || line[level] == '\t')) {
            close_context();
            const char *text = line + level + 1;
            printf("<h%d>", level);
            render_inline(text);
            printf("</h%d>\n", level);
            return;
        }
    }

    /* ── blockquote > ───────────────────────────────────────────────────── */
    if (line[0] == '>') {
        const char *text = line + 1;
        if (*text == ' ') text++;
        if (ctx != CTX_BLOCKQUOTE) {
            close_context();
            printf("<blockquote>\n");
            ctx = CTX_BLOCKQUOTE;
        }
        printf("<p>");
        render_inline(text);
        printf("</p>\n");
        return;
    }

    /* ── unordered list - item ──────────────────────────────────────────── */
    if ((line[0] == '-' || line[0] == '*' || line[0] == '+') &&
         line[1] == ' ') {
        const char *text = line + 2;
        if (ctx != CTX_UL) {
            close_context();
            printf("<ul>\n");
            ctx = CTX_UL;
        }
        printf("<li>");
        render_inline(text);
        printf("</li>\n");
        return;
    }

    /* ── ordered list 1. item ───────────────────────────────────────────── */
    if (isdigit((unsigned char)line[0])) {
        int num = 0;
        int i   = 0;
        while (isdigit((unsigned char)line[i])) { num = num*10 + (line[i]-'0'); i++; }
        if (line[i] == '.' && line[i+1] == ' ') {
            const char *text = line + i + 2;
            if (ctx != CTX_OL) {
                close_context();
                printf("<ol>\n");
                ctx = CTX_OL;
            }
            (void)num;
            printf("<li>");
            render_inline(text);
            printf("</li>\n");
            return;
        }
    }

    /* ── paragraph ──────────────────────────────────────────────────────── */
    if (ctx == CTX_UL || ctx == CTX_OL || ctx == CTX_BLOCKQUOTE)
        close_context();

    if (ctx != CTX_PARA) {
        printf("<p>");
        ctx = CTX_PARA;
    } else {
        printf("\n");   /* soft line break inside paragraph */
    }
    render_inline(line);
}

/* ── HTML header / footer ───────────────────────────────────────────────── */
static void print_header(void) {
    printf("<!DOCTYPE html>\n"
           "<html lang=\"en\">\n"
           "<head>\n"
           "<meta charset=\"UTF-8\">\n"
           "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n"
           "<title>Document</title>\n"
           "<style>\n"
           "  :root { --bg:#1e1e2e; --fg:#cdd6f4; --acc:#89b4fa;"
           " --code-bg:#313244; --hr:#45475a; }\n"
           "  * { box-sizing:border-box; margin:0; padding:0; }\n"
           "  body { background:var(--bg); color:var(--fg);"
           " font-family:system-ui,sans-serif; font-size:16px;"
           " line-height:1.7; padding:2rem; max-width:860px; margin:0 auto; }\n"
           "  h1,h2,h3,h4,h5,h6 { color:var(--acc); margin:1.4em 0 .5em; }\n"
           "  h1 { font-size:2rem; border-bottom:2px solid var(--acc); padding-bottom:.3em; }\n"
           "  h2 { font-size:1.5rem; }\n"
           "  h3 { font-size:1.25rem; }\n"
           "  p { margin:.75em 0; }\n"
           "  a { color:#89dceb; }\n"
           "  strong { color:#f38ba8; }\n"
           "  em { color:#fab387; font-style:italic; }\n"
           "  code { background:var(--code-bg); padding:.15em .35em;"
           " border-radius:4px; font-family:monospace; font-size:.9em; }\n"
           "  pre { background:var(--code-bg); padding:1rem;"
           " border-radius:8px; overflow-x:auto; margin:1em 0; }\n"
           "  pre code { background:none; padding:0; font-size:.88em; }\n"
           "  blockquote { border-left:4px solid var(--acc);"
           " padding:.5em 1em; margin:1em 0; opacity:.85; }\n"
           "  ul,ol { margin:.75em 0 .75em 1.8em; }\n"
           "  li { margin:.25em 0; }\n"
           "  hr { border:none; border-top:1px solid var(--hr); margin:2em 0; }\n"
           "</style>\n"
           "</head>\n"
           "<body>\n");
}

static void print_footer(void) {
    close_context();
    printf("</body>\n</html>\n");
}

/* ── main ───────────────────────────────────────────────────────────────── */
int main(int argc, char *argv[]) {
    FILE *fp = stdin;

    if (argc >= 2) {
        fp = fopen(argv[1], "r");
        if (!fp) {
            fprintf(stderr, "md2html: cannot open '%s'\n", argv[1]);
            return 1;
        }
    }

    print_header();

    char line[MAX_LINE];
    while (fgets(line, sizeof line, fp))
        process_line(line);

    print_footer();

    if (fp != stdin) fclose(fp);
    return 0;
}
