// Console input and output.
// Input is from the keyboard or serial port.
// Output is written to the screen and serial port.

#include "types.h"
#include "defs.h"
#include "param.h"
#include "traps.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "x86.h"

static void consputc(int);

//!!Change 3!!
static void consmove(int delta);

static int panicked = 0;

static struct {
  struct spinlock lock;
  int locking;
} cons;

static void
printint(int xx, int base, int sign)
{
  static char digits[] = "0123456789abcdef";
  char buf[16];
  int i;
  uint x;

  if(sign && (sign = xx < 0))
    x = -xx;
  else
    x = xx;

  i = 0;
  do{
    buf[i++] = digits[x % base];
  }while((x /= base) != 0);

  if(sign)
    buf[i++] = '-';

  while(--i >= 0)
    consputc(buf[i]);
}
//PAGEBREAK: 50

// Print to the console. only understands %d, %x, %p, %s.
void
cprintf(char *fmt, ...)
{
  int i, c, locking;
  uint *argp;
  char *s;

  locking = cons.locking;
  if(locking)
    acquire(&cons.lock);

  if (fmt == 0)
    panic("null fmt");

  argp = (uint*)(void*)(&fmt + 1);
  for(i = 0; (c = fmt[i] & 0xff) != 0; i++){
    if(c != '%'){
      consputc(c);
      continue;
    }
    c = fmt[++i] & 0xff;
    if(c == 0)
      break;
    switch(c){
    case 'd':
      printint(*argp++, 10, 1);
      break;
    case 'x':
    case 'p':
      printint(*argp++, 16, 0);
      break;
    case 's':
      if((s = (char*)*argp++) == 0)
        s = "(null)";
      for(; *s; s++)
        consputc(*s);
      break;
    case '%':
      consputc('%');
      break;
    default:
      // Print unknown % sequence to draw attention.
      consputc('%');
      consputc(c);
      break;
    }
  }

  if(locking)
    release(&cons.lock);
}

void
panic(char *s)
{
  int i;
  uint pcs[10];

  cli();
  cons.locking = 0;
  // use lapiccpunum so that we can call panic from mycpu()
  cprintf("lapicid %d: panic: ", lapicid());
  cprintf(s);
  cprintf("\n");
  getcallerpcs(&s, pcs);
  for(i=0; i<10; i++)
    cprintf(" %p", pcs[i]);
  panicked = 1; // freeze other CPU
  for(;;)
    ;
}

//PAGEBREAK: 50
#define BACKSPACE 0x100
#define CRTPORT 0x3d4
static ushort *crt = (ushort*)P2V(0xb8000);  // CGA memory


//!!Change 12!!
static void
cgaputc_color(int c, int color)
{
  int pos;

  outb(CRTPORT, 14);
  pos = inb(CRTPORT+1) << 8;
  outb(CRTPORT, 15);
  pos |= inb(CRTPORT+1);

  if(c == '\n')
    pos += 80 - pos%80;
  else if(c == BACKSPACE){
    if(pos > 0)
      --pos;
  } else
    crt[pos++] = (c & 0xff) | ((color & 0xff) << 8);

  if(pos < 0 || pos > 25*80)
    panic("pos under/overflow");

  if((pos/80) >= 24){
    memmove(crt, crt+80, sizeof(crt[0])*23*80);
    pos -= 80;
    memset(crt+pos, 0, sizeof(crt[0])*(24*80-pos));
  }

  outb(CRTPORT, 14);
  outb(CRTPORT+1, pos>>8);
  outb(CRTPORT, 15);
  outb(CRTPORT+1, pos);

  crt[pos] = ' ' | 0x0700;
}

static void
cgaputc(int c)
{
  cgaputc_color(c, 0x07);
}


//!!Change 13!!
static void
consputc_color(int c, int selected)
{
  if(panicked){
    cli();
    for(;;)
      ;
  }

  if(c == BACKSPACE){
    uartputc('\b');
    uartputc(' ');
    uartputc('\b');
  }
  else if(selected){
    uartputc(0x1b);
    uartputc('[');
    uartputc('7');
    uartputc('m');

    uartputc(c);

    uartputc(0x1b);
    uartputc('[');
    uartputc('0');
    uartputc('m');
  }
  else{
    uartputc(c);
  }

  if(selected)
    cgaputc_color(c, 0x70);
  else
    cgaputc(c);
}

void
consputc(int c)
{
  consputc_color(c, 0);
}

//!!Change 4!!
// Move the terminal and VGA cursors without changing screen contents.
static void consmove(int delta)
{
  int pos, n;

  if(delta == 0)
    return;

  n = delta < 0 ? -delta : delta;

  uartputc(0x1b);
  uartputc('[');

  if(n >= 100)
    uartputc('0' + n/100);
  if(n >= 10)
    uartputc('0' + (n/10)%10);

  uartputc('0' + n%10);
  uartputc(delta < 0 ? 'D' : 'C');

  outb(CRTPORT, 14);
  pos = inb(CRTPORT+1) << 8;
  outb(CRTPORT, 15);
  pos |= inb(CRTPORT+1);

  pos += delta;

  if(pos < 0)
    pos = 0;
  if(pos >= 25*80)
    pos = 25*80 - 1;

  outb(CRTPORT, 14);
  outb(CRTPORT+1, pos >> 8);
  outb(CRTPORT, 15);
  outb(CRTPORT+1, pos);
}

//!!Change 2!!
//!!Change 11!!
#define INPUT_BUF 128
struct {
  char buf[INPUT_BUF];
  uint r;  // Read index
  uint w;  // Write index
  uint e;  // Edit index
  uint c;  // Cursor position

  uint sel_start;  // Selection start
  uint sel_end;    // Selection end
  int sel_mode;    // 0: inactive, 1: selecting, 2: selected
} input;

//!!Change 19!!
// Temporary clipboard for copy/paste operations.
static char clipboard[INPUT_BUF];
static uint clipboard_len;

#define C(x)  ((x)-'@')  // Control-x

//!!Change 5!!
#define KEY_LF 0xE4
#define KEY_RT 0xE5


//!!Change 14!!
// Redraw the current input line and highlight selected characters.
static void
redraw_input(void)
{
  int i;
  int lo, hi, cursor, tmp;
  int selected;

  cursor = input.c;
  lo = input.sel_start;
  hi = input.sel_end;

  // Normalize selection boundaries.
  if(lo > hi){
    tmp = lo;
    lo = hi;
    hi = tmp;
  }

  // Move to the beginning of the input line.
  consmove((int)input.w - (int)input.c);

  // Redraw the input buffer.
  for(i = input.w; i < input.e; i++){
    selected = (input.sel_mode != 0 &&
                i >= lo && i < hi);

    consputc_color(
      input.buf[i % INPUT_BUF],
      selected
    );
  }

  // Restore cursor position.
  consmove(cursor - (int)input.e);
}


void
consoleintr(int (*getc)(void))
{
  //!!Change 7!!
  //!!Change 17!!
  //!!Change 19!!
  int c, doprocdump = 0, i, n;
  uint start, end;
  uint paste_len, remove_len;
  uint old_e, old_c, display_end;

  acquire(&cons.lock);
  while((c = getc()) >= 0){
    switch(c){

    //!!Change 6!!
    //!!Change 16!!
    case KEY_LF:
      if(input.c > input.w){
        input.c--;
        consmove(-1);

        if(input.sel_mode == 1){
          input.sel_end = input.c;
          redraw_input();
        }
      }
      break;

    case KEY_RT:
      if(input.c < input.e){
        input.c++;
        consmove(1);

        if(input.sel_mode == 1){
          input.sel_end = input.c;
          redraw_input();
        }
      }
      break;

    case C('Q'):
      while(input.c > input.w){
        input.c--;
        consmove(-1);
      }

      if(input.sel_mode == 1){
        input.sel_end = input.c;
        redraw_input();
      }
      break;

    case C('E'):
      while(input.c < input.e){
        input.c++;
        consmove(1);
      }

      if(input.sel_mode == 1){
        input.sel_end = input.c;
        redraw_input();
      }
      break;

    //!!Change 15!!
    case C('I'):  // Start or finish selection.
      if(input.sel_mode == 0 || input.sel_mode == 2){
        input.sel_start = input.c;
        input.sel_end = input.c;
        input.sel_mode = 1;
      }
      else {
        input.sel_end = input.c;
        input.sel_mode = 2;
      }

      redraw_input();
      break;

    //!!Change 19!!
    // Copy selected text into clipboard.
    case C('C'):

      if(input.sel_mode == 2 &&
        input.sel_start != input.sel_end){

        // Normalize selection boundaries.
        start = input.sel_start < input.sel_end ?
                input.sel_start : input.sel_end;

        end = input.sel_start > input.sel_end ?
              input.sel_start : input.sel_end;

        // Save selected text length.
        clipboard_len = end - start;

        // Copy selected characters.
        for(i = 0; i < (int)clipboard_len; i++)
          clipboard[i] =
            input.buf[(start + i) % INPUT_BUF];
      }

      // Keep selection active after copying.
      break;

    
    //!!Change 19!!
    // Paste clipboard contents at cursor or replace selection.
    case C('V'):

      old_c = input.c;
      old_e = input.e;

      start = input.c;
      end = input.c;
      remove_len = 0;

      // Check whether a completed selection exists.
      if(input.sel_mode == 2 &&
        input.sel_start != input.sel_end){

        start = input.sel_start < input.sel_end ?
                input.sel_start : input.sel_end;

        end = input.sel_start > input.sel_end ?
              input.sel_start : input.sel_end;

        remove_len = end - start;
      }

      paste_len = clipboard_len;

      // Empty clipboard: do not modify the input.
      if(paste_len == 0){
        if(input.sel_mode != 0){
          input.sel_start = input.c;
          input.sel_end = input.c;
          input.sel_mode = 0;
          redraw_input();
        }
        break;
      }

      // Check available input buffer capacity.
      if(paste_len > INPUT_BUF -
        (input.e - input.r - remove_len)){

        if(input.sel_mode != 0){
          input.sel_start = input.c;
          input.sel_end = input.c;
          input.sel_mode = 0;
          redraw_input();
        }

        break;
      }

      // Remove selected characters by shifting suffix left.
      for(i = 0; i < (int)(input.e - end); i++)
        input.buf[(start + i) % INPUT_BUF] =
          input.buf[(end + i) % INPUT_BUF];

      input.e -= remove_len;
      input.c = start;

      // Make room for clipboard contents.
      for(i = input.e; i > input.c; i--)
        input.buf[(i + paste_len - 1) % INPUT_BUF] =
          input.buf[(i - 1) % INPUT_BUF];

      // Insert clipboard contents.
      for(i = 0; i < (int)paste_len; i++)
        input.buf[(input.c + i) % INPUT_BUF] =
          clipboard[i];

      input.e += paste_len;
      input.c += paste_len;

      // End selection after paste.
      input.sel_start = input.c;
      input.sel_end = input.c;
      input.sel_mode = 0;

      // Redraw input line.
      consmove((int)input.w - (int)old_c);

      for(i = input.w; i < input.e; i++)
        consputc(input.buf[i % INPUT_BUF]);

      // Clear remaining cells from previous input.
      display_end = input.e > old_e ? input.e : old_e;

      for(i = input.e; i < display_end; i++)
        consputc(' ');

      // Restore cursor position.
      consmove((int)input.c - (int)display_end);

      break;

    case C('P'):  // Process listing.
      // procdump() locks cons.lock indirectly; invoke later
      doprocdump = 1;
      break;

      //!!Change 8!!
    case C('U'):  // Kill current input line.
      n = input.e - input.w;
      consmove((int)input.w - (int)input.c);

      for(i = 0; i < n; i++)
        consputc(' ');

      consmove(-n);
      input.e = input.w;
      input.c = input.w;
      //!!Change 17!!
      input.sel_start = input.c;
      input.sel_end = input.c;
      input.sel_mode = 0;
      break;

      //!!Change 9!!
      //!!Change 17!!
    case C('H'): case '\x7f':  // Backspace

      // Use the selected range when selection has been completed.
      // Otherwise, delete the single character before the cursor.
      if(input.sel_mode == 2 && input.sel_start != input.sel_end){
        start = input.sel_start < input.sel_end ?
                input.sel_start : input.sel_end;

        end = input.sel_start > input.sel_end ?
              input.sel_start : input.sel_end;
      }
      else if(input.c > input.w){
        start = input.c - 1;
        end = input.c;
      }
      else{
        start = input.c;
        end = input.c;
      }

      if(start < end){
        n = end - start;

        // Move the physical cursor to the beginning of the range.
        consmove((int)start - (int)input.c);

        // Shift the suffix left to overwrite the deleted range.
        for(i = 0; i < (int)(input.e - end); i++)
          input.buf[(start + i) % INPUT_BUF] =
            input.buf[(end + i) % INPUT_BUF];

        input.e -= n;
        input.c = start;

        // Any deletion ends the current selection.
        input.sel_start = input.c;
        input.sel_end = input.c;
        input.sel_mode = 0;

        // Redraw the edited line and clear the cells left at its end.
        consmove((int)input.w - (int)input.c);

        for(i = input.w; i < input.e; i++)
          consputc(input.buf[i % INPUT_BUF]);

        for(i = 0; i < n; i++)
          consputc(' ');

        // Restore the cursor to the beginning of the deleted range.
        consmove((int)input.c - (int)(input.e + n));
      }
      else if(input.sel_mode != 0){

        // Cancel an unfinished or empty selection without deleting text.
        input.sel_start = input.c;
        input.sel_end = input.c;
        input.sel_mode = 0;

        redraw_input();
      }

      break;

      //!!Change 10!!
    default:
      if(c != 0 && input.e-input.r < INPUT_BUF){
        c = (c == '\r') ? '\n' : c;

        // Enter and Ctrl+D are always handled at the end.
        if(c == '\n' || c == C('D')){

            //!!Change 17!!
            // A submitted line must not carry a selection into the next line.
          if(input.sel_mode != 0){
            input.sel_start = input.c;
            input.sel_end = input.c;
            input.sel_mode = 0;
            redraw_input();
          }

          if(input.c < input.e){
            consmove((int)(input.e - input.c));
            input.c = input.e;
          }

          input.buf[input.e++ % INPUT_BUF] = c;
          consputc(c);
          input.c = input.e;
        }
        else {
          //!!Change 18!!
          uint old_e;
          int replace_selection;

          replace_selection = 0;

          // Check whether a completed, non-empty selection exists.
          if(input.sel_mode == 2 &&
            input.sel_start != input.sel_end){

            start = input.sel_start < input.sel_end ?
                    input.sel_start : input.sel_end;

            end = input.sel_start > input.sel_end ?
                  input.sel_start : input.sel_end;

            old_e = input.e;

            // Move the physical cursor to the beginning of selection.
            consmove((int)start - (int)input.c);

            // Remove the selected range from the input buffer.
            for(i = 0; i < (int)(input.e - end); i++)
              input.buf[(start+i) % INPUT_BUF] =
                input.buf[(end+i) % INPUT_BUF];

            input.e -= end - start;
            input.c = start;

            replace_selection = 1;
          }

          // Clear selection state after editing.
          if(input.sel_mode != 0){
            input.sel_start = input.c;
            input.sel_end = input.c;
            input.sel_mode = 0;

            // Remove any unfinished selection highlight.
            if(!replace_selection)
              redraw_input();
          }

          // Insert the new character at the current cursor.
          for(i = input.e; i > input.c; i--)
            input.buf[i % INPUT_BUF] =
              input.buf[(i-1) % INPUT_BUF];

          input.buf[input.c % INPUT_BUF] = c;
          input.e++;

          // Redraw the remaining text.
          n = input.e - input.c;

          for(i = 0; i < n; i++)
            consputc(input.buf[(input.c+i) % INPUT_BUF]);

          // Move cursor after the inserted character.
          input.c++;

          input.sel_start = input.c;
          input.sel_end = input.c;

          if(replace_selection){

            // Clear screen cells left by the removed characters.
            for(i = 0; i < (int)(old_e - input.e); i++)
              consputc(' ');

            // Restore cursor to its logical position.
            consmove((int)input.c - (int)old_e);
          }
          else{
            // Preserve normal insertion behavior.
            consmove(-(n-1));
          }
        }

        if(c == '\n' || c == C('D') ||
           input.e == input.r+INPUT_BUF){

          if(input.c < input.e){
            consmove((int)(input.e-input.c));
            input.c = input.e;
          }

          //!!Change 17!!
          // Clear any remaining selection before committing the input line.
          if(input.sel_mode != 0){
            input.sel_start = input.c;
            input.sel_end = input.c;
            input.sel_mode = 0;
            redraw_input();
          }

          input.w = input.e;

          input.sel_start = input.c;
          input.sel_end = input.c;
          input.sel_mode = 0;

          wakeup(&input.r);
        }
      }
      break;

    }
  }
  release(&cons.lock);
  if(doprocdump) {
    procdump();  // now call procdump() wo. cons.lock held
  }
}

int
consoleread(struct inode *ip, char *dst, int n)
{
  uint target;
  int c;

  iunlock(ip);
  target = n;
  acquire(&cons.lock);
  while(n > 0){
    while(input.r == input.w){
      if(myproc()->killed){
        release(&cons.lock);
        ilock(ip);
        return -1;
      }
      sleep(&input.r, &cons.lock);
    }
    c = input.buf[input.r++ % INPUT_BUF];
    if(c == C('D')){  // EOF
      if(n < target){
        // Save ^D for next time, to make sure
        // caller gets a 0-byte result.
        input.r--;
      }
      break;
    }
    *dst++ = c;
    --n;
    if(c == '\n')
      break;
  }
  release(&cons.lock);
  ilock(ip);

  return target - n;
}

int
consolewrite(struct inode *ip, char *buf, int n)
{
  int i;

  iunlock(ip);
  acquire(&cons.lock);
  for(i = 0; i < n; i++)
    consputc(buf[i] & 0xff);
  release(&cons.lock);
  ilock(ip);

  return n;
}

void
consoleinit(void)
{
  initlock(&cons.lock, "console");

  devsw[CONSOLE].write = consolewrite;
  devsw[CONSOLE].read = consoleread;
  cons.locking = 1;

  ioapicenable(IRQ_KBD, 0);
}

