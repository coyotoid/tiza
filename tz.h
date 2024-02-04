typedef int32_t cell;
typedef uint8_t byte;
typedef void (*io_handler)(void);

#define KERNEL "boot.bin"
#define CELL_SIZE (sizeof(cell)*8)
#define MEMORYSIZE 65536
#define STACKSIZE 64
#define ADDRSIZE 128
#define IO_DEVICES 3

static void print_stack();
static void panic(const char *, ...);
static void execute(byte);
static void dev0(void);
static void dev1(void);
static void dev2(void);
