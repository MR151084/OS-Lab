// Shell.

#include "types.h"
#include "user.h"
#include "fcntl.h"

// Parsed command representation
#define EXEC  1
#define REDIR 2
#define PIPE  3
#define LIST  4
#define BACK  5

#define MAXARGS 10


//!!Change 1!!
#define MAX_ALIAS 10
#define MAX_ALIAS_NAME 100
#define MAX_ALIAS_CMD 100


//!!Change 1!!
#define HISTORY_SIZE 10
#define HISTORY_CMD_LEN 100

struct history_entry {
  int number;
  char command[HISTORY_CMD_LEN];
};

static struct history_entry history_entries[HISTORY_SIZE];
static int history_count = 0;
static int history_next_number = 1;

//!!Change 1!!
static int history_next_slot = 0;


struct alias {
  int used;
  char name[MAX_ALIAS_NAME];
  char command[MAX_ALIAS_CMD];
};

static struct alias aliases[MAX_ALIAS];


struct cmd {
  int type;
};

struct execcmd {
  int type;
  char *argv[MAXARGS];
  char *eargv[MAXARGS];
};

struct redircmd {
  int type;
  struct cmd *cmd;
  char *file;
  char *efile;
  int mode;
  int fd;
};

struct pipecmd {
  int type;
  struct cmd *left;
  struct cmd *right;
};

struct listcmd {
  int type;
  struct cmd *left;
  struct cmd *right;
};

struct backcmd {
  int type;
  struct cmd *cmd;
};

int fork1(void);  // Fork but panics on failure.
void panic(char*);
struct cmd *parsecmd(char*);

//!!Change 1!!
static int is_history_command(char *line);


//!!Change 1!!
static int expand_alias(char *line, char *dst, int dst_size);


// Execute cmd.  Never returns.
void
runcmd(struct cmd *cmd)
{
  int p[2];
  struct backcmd *bcmd;
  struct execcmd *ecmd;
  struct listcmd *lcmd;
  struct pipecmd *pcmd;
  struct redircmd *rcmd;

  if(cmd == 0)
    exit();

  switch(cmd->type){
  default:
    panic("runcmd");

  case EXEC:
    ecmd = (struct execcmd*)cmd;
    if(ecmd->argv[0] == 0)
      exit();

    // Shell command processes inherit Q0 from the shell. Move each
    // external command to the normal default scheduling configuration.
    if(setqueue(getpid(), Q2) < 0 ||
       setpriority(getpid(), 5) < 0){
      printf(2, "scheduler: cannot configure command process\n");
      exit();
    }

    exec(ecmd->argv[0], ecmd->argv);
    printf(2, "exec %s failed\n", ecmd->argv[0]);
    break;

  case REDIR:
    rcmd = (struct redircmd*)cmd;
    close(rcmd->fd);
    if(open(rcmd->file, rcmd->mode) < 0){
      printf(2, "open %s failed\n", rcmd->file);
      exit();
    }
    runcmd(rcmd->cmd);
    break;

  case LIST:
    lcmd = (struct listcmd*)cmd;
    if(fork1() == 0)
      runcmd(lcmd->left);
    wait();
    runcmd(lcmd->right);
    break;

  case PIPE:
    pcmd = (struct pipecmd*)cmd;
    if(pipe(p) < 0)
      panic("pipe");
    if(fork1() == 0){
      close(1);
      dup(p[1]);
      close(p[0]);
      close(p[1]);
      runcmd(pcmd->left);
    }
    if(fork1() == 0){
      close(0);
      dup(p[0]);
      close(p[0]);
      close(p[1]);
      runcmd(pcmd->right);
    }
    close(p[0]);
    close(p[1]);
    wait();
    wait();
    break;

  case BACK:
    bcmd = (struct backcmd*)cmd;
    if(fork1() == 0)
      runcmd(bcmd->cmd);
    break;
  }
  exit();
}

int
getcmd(char *buf, int nbuf)
{
  printf(2, "$ ");
  memset(buf, 0, nbuf);
  gets(buf, nbuf);
  if(buf[0] == 0) // EOF
    return -1;
  return 0;
}


//!!Change 1!!
// Add a command to the history ring buffer.
static void
add_history(char *command)
{
  int len, i, slot, nonempty;

  len = strlen(command);

  // Remove trailing newline and carriage return.
  while(len > 0 &&
        (command[len-1] == '\n' || command[len-1] == '\r'))
    len--;

  // Ignore empty or whitespace-only commands.
  nonempty = 0;

  for(i = 0; i < len; i++){
    if(!strchr(" \t\r\n\v", command[i])){
      nonempty = 1;
      break;
    }
  }

  if(!nonempty)
    return;

  // Keep the command null-terminated.
  if(len >= HISTORY_CMD_LEN)
    len = HISTORY_CMD_LEN - 1;

  slot = history_next_slot;

  history_entries[slot].number = history_next_number;

  for(i = 0; i < len; i++)
    history_entries[slot].command[i] = command[i];

  history_entries[slot].command[len] = '\0';

  history_next_number++;

  // Advance the ring buffer.
  history_next_slot = (history_next_slot + 1) % HISTORY_SIZE;

  if(history_count < HISTORY_SIZE)
    history_count++;
}


// Return the physical slot of the oldest retained command.
static int
history_oldest_slot(void)
{
  return (history_next_slot - history_count + HISTORY_SIZE)
         % HISTORY_SIZE;
}


// Print history entries in chronological order.
static void
print_history(void)
{
  int first, i, slot;

  if(history_count == 0){
    printf(1, "history: no commands\n");
    return;
  }

  first = history_oldest_slot();

  for(i = 0; i < history_count; i++){
    slot = (first + i) % HISTORY_SIZE;

    printf(1, "%d  %s\n",
           history_entries[slot].number,
           history_entries[slot].command);
  }
}


// Check whether the complete command is exactly "history".
static int
is_history_command(char *line)
{
  char *p;

  p = line;

  // Skip leading whitespace.
  while(*p && strchr(" \t\r\n\v", *p))
    p++;

  if(p[0] != 'h' || p[1] != 'i' || p[2] != 's' ||
     p[3] != 't' || p[4] != 'o' || p[5] != 'r' ||
     p[6] != 'y')
    return 0;

  p += 7;

  // Skip trailing whitespace.
  while(*p && strchr(" \t\r\n\v", *p))
    p++;

  return *p == '\0';
}


//!!Change 1!!
// Expand !!, !number, and !prefix.
// Return values:
//  1: command was expanded
//  0: input was not a history expansion
// -1: invalid or unmatched history expansion
static int
expand_history(char *line, char *dst, int dst_size)
{
  char *p, *end, *q;

  int line_len, selector_len, prefix_len;
  int i, j, first, slot, found;
  int number, digit, is_number, overflow;

  if(dst_size <= 0)
    return -1;

  p = line;

  // Skip leading whitespace.
  while(*p && strchr(" \t\r\n\v", *p))
    p++;

  end = line + strlen(line);

  // Ignore trailing whitespace while checking the selector.
  while(end > p && strchr(" \t\r\n\v", end[-1]))
    end--;

  // Normal commands are copied unchanged.
  if(p == end || *p != '!'){
    line_len = strlen(line);

    if(line_len >= dst_size)
      return -1;

    for(i = 0; i <= line_len; i++)
      dst[i] = line[i];

    return 0;
  }

  // A history selector must be a single token.
  for(q = p; q < end; q++){
    if(strchr(" \t\r\n\v", *q))
      return -1;
  }

  selector_len = end - p;

  if(history_count == 0)
    return -1;

  found = -1;

  // Case 1: !!
  if(selector_len == 2 && p[1] == '!'){

    found = (history_next_slot + HISTORY_SIZE - 1)
            % HISTORY_SIZE;

  } else {

    // Check whether the selector contains only digits.
    is_number = (selector_len > 1);

    for(q = p + 1; q < end; q++){
      if(*q < '0' || *q > '9'){
        is_number = 0;
        break;
      }
    }

    // Case 2: !number
    if(is_number){

      number = 0;
      overflow = 0;

      for(q = p + 1; q < end; q++){

        digit = *q - '0';

        // Prevent integer overflow.
        if(number > 214748364 ||
           (number == 214748364 && digit > 7)){
          overflow = 1;
          break;
        }

        number = number * 10 + digit;
      }

      if(overflow)
        return -1;

      first = history_oldest_slot();

      for(i = 0; i < history_count; i++){

        slot = (first + i) % HISTORY_SIZE;

        if(history_entries[slot].number == number){
          found = slot;
          break;
        }
      }

    } else {

      // Case 3: !prefix
      prefix_len = selector_len - 1;

      if(prefix_len == 0)
        return -1;

      first = history_oldest_slot();

      // Search from newest to oldest.
      for(i = history_count - 1; i >= 0; i--){

        slot = (first + i) % HISTORY_SIZE;

        line_len = strlen(history_entries[slot].command);

        if(line_len < prefix_len)
          continue;

        for(j = 0; j < prefix_len; j++){

          if(history_entries[slot].command[j] != p[j+1])
            break;
        }

        if(j == prefix_len){
          found = slot;
          break;
        }
      }
    }
  }

  // No matching command was found.
  if(found < 0)
    return -1;

  // Copy the selected command to the destination buffer.
  line_len = strlen(history_entries[found].command);

  if(line_len >= dst_size)
    return -1;

  for(i = 0; i <= line_len; i++)
    dst[i] = history_entries[found].command[i];

  return 1;
}


//!!Change 1!!
// Define or update an alias.
// Return 1 if the input was an alias definition.
static int
set_alias(char *line)
{
  char *p, *eq, *command, *command_end;
  int name_len, command_len;
  int i, j, slot, free_slot, same;

  p = line;

  while(*p && strchr(" \t\r\n\v", *p))
    p++;

  // Check whether the command starts with "alias".
  if(p[0] != 'a' || p[1] != 'l' || p[2] != 'i' ||
     p[3] != 'a' || p[4] != 's' ||
     (p[5] != ' ' && p[5] != '\t' &&
      p[5] != '\r' && p[5] != '\n'))
    return 0;

  p += 5;

  while(*p == ' ' || *p == '\t')
    p++;

  // Find the '=' separator.
  eq = p;

  while(*eq && *eq != '=' && *eq != '\r' && *eq != '\n')
    eq++;

  if(*eq != '='){
    printf(2, "alias: expected name=command\n");
    return 1;
  }

  name_len = eq - p;

  if(name_len <= 0 || name_len >= MAX_ALIAS_NAME){
    printf(2, "alias: invalid or too long name\n");
    return 1;
  }

  // Alias names cannot contain whitespace.
  for(i = 0; i < name_len; i++){
    if(strchr(" \t\r\n\v", p[i])){
      printf(2, "alias: invalid name\n");
      return 1;
    }
  }

  command = eq + 1;

  while(*command == ' ' || *command == '\t')
    command++;

  // Remove the trailing newline.
  command_end = command + strlen(command);

  while(command_end > command &&
        (command_end[-1] == '\n' || command_end[-1] == '\r'))
    command_end--;

  command_len = command_end - command;

  if(command_len <= 0 || command_len >= MAX_ALIAS_CMD){
    printf(2, "alias: invalid or too long command\n");
    return 1;
  }

  slot = -1;
  free_slot = -1;

  // Search for an existing alias or an empty slot.
  for(i = 0; i < MAX_ALIAS; i++){

    if(!aliases[i].used){
      if(free_slot < 0)
        free_slot = i;

      continue;
    }

    same = (strlen(aliases[i].name) == name_len);

    if(same){
      for(j = 0; j < name_len; j++){
        if(aliases[i].name[j] != p[j]){
          same = 0;
          break;
        }
      }
    }

    if(same){
      slot = i;
      break;
    }
  }

  // Use the existing slot when redefining an alias.
  if(slot < 0)
    slot = free_slot;

  if(slot < 0){
    printf(2, "alias: alias table is full\n");
    return 1;
  }

  // Store alias name.
  for(i = 0; i < name_len; i++)
    aliases[slot].name[i] = p[i];

  aliases[slot].name[name_len] = 0;

  // Store corresponding command.
  for(i = 0; i < command_len; i++)
    aliases[slot].command[i] = command[i];

  aliases[slot].command[command_len] = 0;

  aliases[slot].used = 1;

  return 1;
}


//!!Change 1!!
// Expand only the first command word.
// Recursive alias expansion is not performed.
static int
expand_alias(char *line, char *dst, int dst_size)
{
  char *p, *word_end, *rest;
  int prefix_len, word_len, line_len;
  int command_len, rest_len;
  int i, j;

  p = line;

  while(*p && strchr(" \t\r\n\v", *p))
    p++;

  word_end = p;

  while(*word_end &&
        !strchr(" \t\r\n\v<|>&;()", *word_end))
    word_end++;

  word_len = word_end - p;

  if(word_len == 0){
    line_len = strlen(line);

    if(line_len >= dst_size)
      return -1;

    strcpy(dst, line);
    return 0;
  }

  for(i = 0; i < MAX_ALIAS; i++){

    if(!aliases[i].used ||
       strlen(aliases[i].name) != word_len)
      continue;

    for(j = 0; j < word_len; j++){
      if(aliases[i].name[j] != p[j])
        break;
    }

    if(j != word_len)
      continue;

    prefix_len = p - line;
    rest = word_end;

    command_len = strlen(aliases[i].command);
    rest_len = strlen(rest);

    if(prefix_len + command_len + rest_len >= dst_size)
      return -1;

    for(j = 0; j < prefix_len; j++)
      dst[j] = line[j];

    for(j = 0; j < command_len; j++)
      dst[prefix_len + j] = aliases[i].command[j];

    for(j = 0; j <= rest_len; j++)
      dst[prefix_len + command_len + j] = rest[j];

    return 1;
  }

  line_len = strlen(line);

  if(line_len >= dst_size)
    return -1;

  strcpy(dst, line);

  return 0;
}


//!!Change 1!!
int
main(void)
{
  static char buf[100];
  static char history_expanded[100];

  //!!Change 1!!
  static char expanded[100];

  int fd, history_result, command_len;

  // The interactive shell itself is a system process in Q0.
  if(setqueue(getpid(), Q0) < 0 ||
     setpriority(getpid(), 0) < 0){
    printf(2, "scheduler: cannot configure shell\n");
    exit();
  }

  // Ensure that three file descriptors are open.
  while((fd = open("console", O_RDWR)) >= 0){
    if(fd >= 3){
      close(fd);
      break;
    }
  }

  // Read and run input commands.
  //!!Change 1!!
  while(getcmd(buf, sizeof(buf)) >= 0){

    // Apply history expansion before alias expansion.
    history_result = expand_history(buf,
                                    history_expanded,
                                    sizeof(history_expanded));

    if(history_result < 0){
      printf(2, "history: no matching event or invalid expansion\n");
      continue;
    }

    // Display the expanded command before execution.
    if(history_result == 1)
      printf(1, "%s\n", history_expanded);

    // Store the command after history expansion.
    // Do not store !!, !number, or !prefix themselves.
    add_history(history_expanded);

    // Handle alias definitions.
    if(set_alias(history_expanded))
      continue;

    // Expand the first command word.
    if(expand_alias(history_expanded,
                    expanded,
                    sizeof(expanded)) < 0){

      printf(2, "alias: expanded command is too long\n");
      continue;
    }

    // Remove trailing line terminators.
    command_len = strlen(expanded);

    while(command_len > 0 &&
          (expanded[command_len-1] == '\n' ||
           expanded[command_len-1] == '\r')){

      expanded[--command_len] = '\0';
    }

    // Handle the history built-in command.
    if(is_history_command(expanded)){
      print_history();
      continue;
    }

    // Chdir must be called by the parent, not the child.
    if(expanded[0] == 'c' &&
       expanded[1] == 'd' &&
       expanded[2] == ' '){

      if(chdir(expanded+3) < 0)
        printf(2, "cannot cd %s\n", expanded+3);

      continue;
    }

    if(fork1() == 0)
      runcmd(parsecmd(expanded));

    wait();
  }

  exit();
}

void
panic(char *s)
{
  printf(2, "%s\n", s);
  exit();
}

int
fork1(void)
{
  int pid;

  pid = fork();
  if(pid == -1)
    panic("fork");
  return pid;
}

//PAGEBREAK!
// Constructors

struct cmd*
execcmd(void)
{
  struct execcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = EXEC;
  return (struct cmd*)cmd;
}

struct cmd*
redircmd(struct cmd *subcmd, char *file, char *efile, int mode, int fd)
{
  struct redircmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = REDIR;
  cmd->cmd = subcmd;
  cmd->file = file;
  cmd->efile = efile;
  cmd->mode = mode;
  cmd->fd = fd;
  return (struct cmd*)cmd;
}

struct cmd*
pipecmd(struct cmd *left, struct cmd *right)
{
  struct pipecmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = PIPE;
  cmd->left = left;
  cmd->right = right;
  return (struct cmd*)cmd;
}

struct cmd*
listcmd(struct cmd *left, struct cmd *right)
{
  struct listcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = LIST;
  cmd->left = left;
  cmd->right = right;
  return (struct cmd*)cmd;
}

struct cmd*
backcmd(struct cmd *subcmd)
{
  struct backcmd *cmd;

  cmd = malloc(sizeof(*cmd));
  memset(cmd, 0, sizeof(*cmd));
  cmd->type = BACK;
  cmd->cmd = subcmd;
  return (struct cmd*)cmd;
}
//PAGEBREAK!
// Parsing

char whitespace[] = " \t\r\n\v";
char symbols[] = "<|>&;()";

int
gettoken(char **ps, char *es, char **q, char **eq)
{
  char *s;
  int ret;

  s = *ps;
  while(s < es && strchr(whitespace, *s))
    s++;
  if(q)
    *q = s;
  ret = *s;
  switch(*s){
  case 0:
    break;
  case '|':
  case '(':
  case ')':
  case ';':
  case '&':
  case '<':
    s++;
    break;
  case '>':
    s++;
    if(*s == '>'){
      ret = '+';
      s++;
    }
    break;
  default:
    ret = 'a';
    while(s < es && !strchr(whitespace, *s) && !strchr(symbols, *s))
      s++;
    break;
  }
  if(eq)
    *eq = s;

  while(s < es && strchr(whitespace, *s))
    s++;
  *ps = s;
  return ret;
}

int
peek(char **ps, char *es, char *toks)
{
  char *s;

  s = *ps;
  while(s < es && strchr(whitespace, *s))
    s++;
  *ps = s;
  return *s && strchr(toks, *s);
}

struct cmd *parseline(char**, char*);
struct cmd *parsepipe(char**, char*);
struct cmd *parseexec(char**, char*);
struct cmd *nulterminate(struct cmd*);

struct cmd*
parsecmd(char *s)
{
  char *es;
  struct cmd *cmd;

  es = s + strlen(s);
  cmd = parseline(&s, es);
  peek(&s, es, "");
  if(s != es){
    printf(2, "leftovers: %s\n", s);
    panic("syntax");
  }
  nulterminate(cmd);
  return cmd;
}

struct cmd*
parseline(char **ps, char *es)
{
  struct cmd *cmd;

  cmd = parsepipe(ps, es);
  while(peek(ps, es, "&")){
    gettoken(ps, es, 0, 0);
    cmd = backcmd(cmd);
  }
  if(peek(ps, es, ";")){
    gettoken(ps, es, 0, 0);
    cmd = listcmd(cmd, parseline(ps, es));
  }
  return cmd;
}

struct cmd*
parsepipe(char **ps, char *es)
{
  struct cmd *cmd;

  cmd = parseexec(ps, es);
  if(peek(ps, es, "|")){
    gettoken(ps, es, 0, 0);
    cmd = pipecmd(cmd, parsepipe(ps, es));
  }
  return cmd;
}

struct cmd*
parseredirs(struct cmd *cmd, char **ps, char *es)
{
  int tok;
  char *q, *eq;

  while(peek(ps, es, "<>")){
    tok = gettoken(ps, es, 0, 0);
    if(gettoken(ps, es, &q, &eq) != 'a')
      panic("missing file for redirection");
    switch(tok){
    case '<':
      cmd = redircmd(cmd, q, eq, O_RDONLY, 0);
      break;
    case '>':
      cmd = redircmd(cmd, q, eq, O_WRONLY|O_CREATE, 1);
      break;
    case '+':  // >>
      cmd = redircmd(cmd, q, eq, O_WRONLY|O_CREATE, 1);
      break;
    }
  }
  return cmd;
}

struct cmd*
parseblock(char **ps, char *es)
{
  struct cmd *cmd;

  if(!peek(ps, es, "("))
    panic("parseblock");
  gettoken(ps, es, 0, 0);
  cmd = parseline(ps, es);
  if(!peek(ps, es, ")"))
    panic("syntax - missing )");
  gettoken(ps, es, 0, 0);
  cmd = parseredirs(cmd, ps, es);
  return cmd;
}

struct cmd*
parseexec(char **ps, char *es)
{
  char *q, *eq;
  int tok, argc;
  struct execcmd *cmd;
  struct cmd *ret;

  if(peek(ps, es, "("))
    return parseblock(ps, es);

  ret = execcmd();
  cmd = (struct execcmd*)ret;

  argc = 0;
  ret = parseredirs(ret, ps, es);
  while(!peek(ps, es, "|)&;")){
    if((tok=gettoken(ps, es, &q, &eq)) == 0)
      break;
    if(tok != 'a')
      panic("syntax");
    cmd->argv[argc] = q;
    cmd->eargv[argc] = eq;
    argc++;
    if(argc >= MAXARGS)
      panic("too many args");
    ret = parseredirs(ret, ps, es);
  }
  cmd->argv[argc] = 0;
  cmd->eargv[argc] = 0;
  return ret;
}

// NUL-terminate all the counted strings.
struct cmd*
nulterminate(struct cmd *cmd)
{
  int i;
  struct backcmd *bcmd;
  struct execcmd *ecmd;
  struct listcmd *lcmd;
  struct pipecmd *pcmd;
  struct redircmd *rcmd;

  if(cmd == 0)
    return 0;

  switch(cmd->type){
  case EXEC:
    ecmd = (struct execcmd*)cmd;
    for(i=0; ecmd->argv[i]; i++)
      *ecmd->eargv[i] = 0;
    break;

  case REDIR:
    rcmd = (struct redircmd*)cmd;
    nulterminate(rcmd->cmd);
    *rcmd->efile = 0;
    break;

  case PIPE:
    pcmd = (struct pipecmd*)cmd;
    nulterminate(pcmd->left);
    nulterminate(pcmd->right);
    break;

  case LIST:
    lcmd = (struct listcmd*)cmd;
    nulterminate(lcmd->left);
    nulterminate(lcmd->right);
    break;

  case BACK:
    bcmd = (struct backcmd*)cmd;
    nulterminate(bcmd->cmd);
    break;
  }
  return cmd;
}
