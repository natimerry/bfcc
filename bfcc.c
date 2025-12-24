#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef int8_t i8;
typedef int32_t i32;
typedef int64_t i64;
typedef uint32_t u32;
typedef uint64_t u64;
typedef uint8_t u8;
typedef uint16_t u16;
typedef wchar_t wc;

u64 totalstack;
char *load_bf_source(const char *path, size_t *out_len);

typedef enum {
  IR_PTR_ADD,    // move data pointer
  IR_CELL_ADD,   // add to current cell
  IR_SET_ZERO,   // cell = 0
  IR_PUTCHAR,    // output
  IR_GETCHAR,    // input
  IR_LOOP_START, // '['
  IR_LOOP_END    // ']'
} IRKind;

typedef struct {
  IRKind kind;
  int value;
  int jump;
} IR;

void emitx86_64(FILE *out, IR *ir, u64 len) {
  fprintf(out, "global main\n"
               "extern putchar\n"
               "extern getchar\n"
               "\n"
               "section .bss\n"
               "tape: resb %lu\n"
               "\n"
               "section .text\n"
               "main:\n"
               "    lea r12, [rel tape]\n",totalstack);


  for (u64 i =0; i < len; i++)
  {
    if (ir[i].kind == IR_LOOP_START || ir[i].kind == IR_LOOP_END)
      fprintf(out, "\nL%llu:\n",i);
    switch (ir[i].kind)
    {
      case IR_PTR_ADD:
        fprintf(out,"add r12, %d\n\t",ir[i].value);
        break;
      case IR_CELL_ADD:        
        fprintf(out,"add byte [r12], %d\n\t",ir[i].value);
        break;

      case IR_PUTCHAR:
        fprintf(out, "movzx edi, byte [r12]\n\t");
        fprintf(out,"call putchar\n\t");
        break;

      case IR_GETCHAR:
        fprintf(out, "call getchar\n\t");
        fprintf(out, "mov [r12],al\n\t");
        break;

      case IR_LOOP_START:
        fprintf(out, "cmp byte [r12], 0\n\t");
        fprintf(out, "je L%d\n\t",ir[i].jump);
        break;
      case IR_LOOP_END:
        fprintf(out, "cmp byte [r12], 0\n\t");
        fprintf(out, "jne L%d\n\t",ir[i].jump);
        break;
    }
  }

      fprintf(out,
        "xor eax, eax\n\t"
        "ret\n"
    );
}

char *load_bf_source(const char *path, u64 *out_len) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    perror("fopen");
    return NULL;
  }

  if (fseek(f, 0, SEEK_END) != 0) {
    perror("fseek");
    fclose(f);
    return NULL;
  }

  long size = ftell(f);
  if (size < 0) {
    perror("ftell");
    fclose(f);
    return NULL;
  }

  rewind(f);

  char *buf = malloc(size + 1);
  if (!buf) {
    perror("malloc");
    fclose(f);
    return NULL;
  }

  size_t read = fread(buf, 1, size, f);
  fclose(f);

  if (read != (size_t)size) {
    fprintf(stderr, "short read\n");
    free(buf);
    return NULL;
  }

  buf[size] = '\0'; // null-terminate for convenience

  if (out_len)
    *out_len = size;

  return buf;
}

// Lexer is just a standard linked list
typedef struct {
  IR *cur_instruction;
  IR *next_instruction;
} Lexer;

static void push_ir(IR **ir, u64 *len, u64 *cap, IR inst) {
  if (*len == *cap) {
    *cap = (*cap == 0) ? 64 : (*cap * 2);
    *ir = realloc(*ir, *cap * sizeof(IR));
    if (!*ir) {
      perror("realloc");
      exit(1);
    }
  }
  (*ir)[(*len)++] = inst;
}

IR *match_loops(IR *ir, u64 len) {
  u64 *stack = malloc(len * sizeof(u64));

  u64 sp = 0;
  for (int i = 0; i < len; i++) {
    if (ir[i].kind == IR_LOOP_START) {
      stack[sp++] = i;
    } else if (ir[i].kind == IR_LOOP_END) {
      if (sp == 0) {
        fprintf(stderr, "Unmatched ']'\n");
        exit(1);
      }
      u64 j = stack[--sp];
      ir[j].jump = (int)i;
      ir[i].jump = (int)j;
    }
  }

  if (sp != 0) {
    fprintf(stderr, "Unmatched '['\n");
    exit(1);
  }
  free(stack);
}

IR *lex_input(char *src, u64 len, u64 *out_len) {
  IR *ir = NULL;
  u64 ir_len = 0, ir_cap = 0;

  IRKind last_kind = -1;

  for (u64 i = 0; i < len; i++) {
    char c = src[i];

    switch (c) {

    case '>':
    case '<': {
      int delta = (c == '>') ? 1 : -1;
      totalstack += delta;
      if (ir_len > 0 && last_kind == IR_PTR_ADD) {
        ir[ir_len - 1].value += delta;
      } else {
        push_ir(&ir, &ir_len, &ir_cap, (IR){IR_PTR_ADD, delta, -1});
        last_kind = IR_PTR_ADD;
      }
      break;
    }

    case '+':
    case '-': {
      int delta = (c == '+') ? 1 : -1;

      if (ir_len > 0 && last_kind == IR_CELL_ADD) {
        ir[ir_len - 1].value += delta;
      } else {
        push_ir(&ir, &ir_len, &ir_cap, (IR){IR_CELL_ADD, delta, -1});
        last_kind = IR_CELL_ADD;
      }
      break;
    }

    case '.':
      push_ir(&ir, &ir_len, &ir_cap, (IR){IR_PUTCHAR, 0, -1});
      last_kind = IR_PUTCHAR;
      break;

    case ',':
      push_ir(&ir, &ir_len, &ir_cap, (IR){IR_GETCHAR, 0, -1});
      last_kind = IR_GETCHAR;
      break;

    case '[':
      push_ir(&ir, &ir_len, &ir_cap, (IR){IR_LOOP_START, 0, -1});
      last_kind = IR_LOOP_START;
      break;

    case ']':
      push_ir(&ir, &ir_len, &ir_cap, (IR){IR_LOOP_END, 0, -1});
      last_kind = IR_LOOP_END;
      break;

    default:
      /* ignore non-brainfuck characters */
      break;
    }
  }

  *out_len = ir_len;
  return ir;
}
i32 main(i32 argc, char **argv) {

  if (argc < 2) {
    fprintf(stderr, "usage: %s file.bf\n", argv[0]);
    return 1;
  }

  size_t len;
  char *src = load_bf_source(argv[1], &len);
  if (!src)
    return 1;

  u64 output_len;

  IR *last_ir = lex_input(src, len, &output_len);
  match_loops(last_ir, output_len);

  emitx86_64(stdout, last_ir, output_len);
  free(src);
  return 0;
}
