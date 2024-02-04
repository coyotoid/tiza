#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "tz.h"

static cell memory[MEMORYSIZE], stack[STACKSIZE], addr[ADDRSIZE];
static cell registers[16];
static cell *sp, *rp, ip;
static io_handler handlers[IO_DEVICES] = { dev0, dev1, dev2 };

#define EFFECT(in, out) \
	if (in && (sp - stack) < in) panic("stack underflow"); \
	if (out && (sp - stack) > (STACKSIZE - out)) panic("stack overflow");

#define EFFECTr(in, out) \
	if (in && (rp - addr) < in) panic("stack underflow"); \
	if (out && (rp - addr) > (ADDRSIZE - out)) panic("stack overflow");

#define TOS *(sp-1)
#define NOS *(sp-2)
#define PUSH(v) { *sp = v; sp++; }
#define POP(d) { sp--; d = *sp; }
#define PUSHr(v) { *rp = v; rp++; }
#define POPr(d) { rp--; d = *rp; }
#define BINOP(body) EFFECT(2, 1); POP(b); POP(a); PUSH(body)

static void
dev0(void)
{
	cell id;

	EFFECT(1, 1);
	POP(id);
	switch (id) {
	case 0: PUSH(sp - stack); break;
	case 1: PUSH(rp - addr); break;
	case 2: PUSH(ip); break;
	default: panic("invalid core query %d", id);
	}
}
static void
dev1(void)
{
	byte b;

	EFFECT(1, 0);
	POP(b);
	write(1, &b, 1);
}
static void
dev2(void)
{
	int sz;

	EFFECT(0, 1);
	sz = read(0, sp, 1);
	if (sz == 0 || *sp == 3 || *sp == 4) *sp = -1;
	sp++;
}

enum {
	LIT = 1,
	DUP, SWAP, ZAP, PUSH, POP,
	JUMP, JMPF, CALL, CALF, RET,
	LOAD, STOR, RLOD, RSTO,
	EQ, NEQ, GT, LT,
	ADD, SUB, MUL, DIV,
	AND, OR, XOR, NOT, SHFT,
	INT
};

static void
execute(byte op)
{
	cell a, b;
	switch (op) {
	case LIT:  EFFECT(0, 1); PUSH(memory[++ip]); break;
	case DUP:  EFFECT(1, 2); PUSH(TOS); break;
	case SWAP: EFFECT(2, 2); a = TOS; TOS = NOS; NOS = a; break;
	case ZAP:  EFFECT(1, 0); sp--; break;
	case PUSH: EFFECT(1, 0); EFFECTr(0, 1); POP(a); PUSHr(a); break;
	case POP:  EFFECT(0, 1); EFFECTr(1, 0); POPr(a); PUSH(a); break;
	case JUMP: EFFECT(1, 0); POP(ip); ip--; break;
	case JMPF: EFFECT(2, 0); POP(b); POP(a); if (b) ip = a - 1; break;
	case CALL: EFFECT(1, 0); POP(a); PUSHr(ip); ip = a - 1; break;
	case CALF: EFFECT(2, 0);
		   POP(b); POP(a);
		   if (b) { PUSHr(ip); ip = a - 1; } break;
	case RET:  POPr(ip); break;
	case LOAD: EFFECT(1, 1); POP(a); PUSH(memory[a]); break;
	case STOR: EFFECT(2, 0); POP(a); POP(b); memory[b] = a; break;
	case RLOD: EFFECT(1, 1); POP(a); PUSH(registers[a]); break;
	case RSTO: EFFECT(2, 0); POP(a); POP(b); registers[b] = a; break;
	case EQ:   BINOP(a == b ? -1 : 0); break;
	case NEQ:  BINOP(a != b ? -1 : 0); break;
	case GT:   BINOP(a > b ? -1 : 0); break;
	case LT:   BINOP(a < b ? -1 : 0); break;
	case ADD:  BINOP(a + b); break;
	case SUB:  BINOP(a - b); break;
	case MUL:  BINOP(a * b); break;
	case DIV:  EFFECT(2, 2); POP(b); POP(a); PUSH(a / b); PUSH(a % b); break;
	case AND:  BINOP(a & b); break;
	case OR:   BINOP(a | b); break;
	case XOR:  BINOP(a ^ b); break;
	case NOT:  EFFECT(1, 1); TOS = ~TOS; break;
	case SHFT: BINOP(b < 0 ? a >> -b : a << b); break;
	case INT:  EFFECT(1, 0);
		   POP(a);
		   if (a < IO_DEVICES) { handlers[a](); }
		   else { panic("out of bounds device call"); }
		   break;
	default: panic("invalid opcode %02x", op);
	}
}

static void
print_stack()
{
	if (sp == stack) return;
	cell *p = stack;
	fprintf(stderr, "\nStack: ");
	for (; p < (sp - 1); p++)
		fprintf(stderr, "%d ", *p);
	fprintf(stderr, "[TOS: %d]\n", *p);
}

static void
panic(const char *fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	fputs("! ", stderr);
	vfprintf(stderr, fmt, ap);
	fprintf(stderr, " (ip = %d)\n", ip);
	va_end(ap);
	print_stack();
	exit(70);
}

int
main(int argc, char **argv)
{
	for (int i = 0; i < MEMORYSIZE; i++) memory[i] = 0;
	for (int i = 0; i < 16; i++) registers[i] = -1;
	sp = stack;
	rp = addr;
	ip = 0;

	char *fname = KERNEL;
	if (argc == 2) fname = argv[1];

	int fd = open(fname, O_RDONLY, 0666);
	if (fd < 0) {
		fprintf(stderr, "couldn't open `%s`\n", fname);
		exit(66);
	}
	int len = lseek(fd, 0, SEEK_END);
	if (len > MEMORYSIZE * sizeof(cell)) {
		fputs("ROM file is too big\n", stderr);
		exit(65);
	}
	lseek(fd, 0, SEEK_SET);
	read(fd, memory, len);
	close(fd);

	while (ip >= 0 && ip < MEMORYSIZE) {
		cell pack = memory[ip], tmp;
		switch (pack) {
		/* parse superinstructions */
		/* LIT JUMP */
		case 0x701:     ip = memory[ip + 1] - 1; break;
		/* LIT CALL */
		case 0x901:     PUSHr(ip + 1); ip = memory[ip + 1] - 1; break;
		/* OVER */
		case 0x3060205: PUSH(NOS); break;
		/* TUCK */
		case 0x6030502: tmp = TOS; TOS = NOS; NOS = tmp; PUSH(tmp); break;
		default:
			for (int i = 0; i < 4; i++) {
				byte inst = pack & 0xff;
				pack >>= 8;
				if (!inst) continue;
				execute(inst);
			}
		}
		ip++;
	}

	print_stack();
	return 0;
}
