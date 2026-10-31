#include "types.h"
#include "stat.h"
#include "user.h"
#include "fcntl.h"

//!!Change 26!!
// Write all requested bytes to a file descriptor.
static int
write_all(int fd, char *buf, int n)
{
    int written, m;

    written = 0;

    while (written < n)
    {
        m = write(fd, buf + written, n - written);

        if (m <= 0)
            return -1;

        written += m;
    }

    return 0;
}

//!!Change 26!!
// Write one run in character,count; format.
static int
write_run(int fd, char ch, int count)
{
    char record[16], digits[10];
    int len = 0, n = 0;

    record[len++] = ch;
    record[len++] = ',';

    // Convert count to decimal.
    do
    {
        digits[n++] = '0' + count % 10;
        count /= 10;
    } while (count > 0);

    // Write digits in the correct order.
    while (n > 0)
        record[len++] = digits[--n];

    record[len++] = ';';

    return write_all(fd, record, len);
}

//!!Change 26!!
// Encode consecutive equal characters.
static int
compress(int in_fd, int out_fd)
{
    char buf[512], prev;
    int n, i, count;

    count = 0;

    while ((n = read(in_fd, buf, sizeof(buf))) > 0)
    {

        for (i = 0; i < n; i++)
        {

            if (count == 0)
            {
                prev = buf[i];
                count = 1;
            }
            else if (buf[i] == prev && count < 0x7fffffff)
            {
                count++;
            }
            else
            {

                if (write_run(out_fd, prev, count) < 0)
                    return -1;

                prev = buf[i];
                count = 1;
            }
        }
    }

    if (n < 0)
        return -1;

    // Write the last run.
    if (count > 0)
    {
        if (write_run(out_fd, prev, count) < 0)
            return -1;
    }

    return 0;
}

//!!Change 26!!
// Decode character,count; records.
static int
decompress(int in_fd, int out_fd)
{
    char buf[512], output[512], ch;
    int n, i, state, count, digit, chunk;

    // 0: Read character
    // 1: Expect comma
    // 2: Read count
    state = 0;
    count = 0;

    while ((n = read(in_fd, buf, sizeof(buf))) > 0)
    {

        for (i = 0; i < n; i++)
        {

            if (state == 0)
            {
                ch = buf[i];
                state = 1;
            }
            else if (state == 1)
            {

                if (buf[i] != ',')
                    return -2;

                count = 0;
                state = 2;
            }
            else if (buf[i] >= '0' && buf[i] <= '9')
            {

                digit = buf[i] - '0';

                if (count > (0x7fffffff - digit) / 10)
                    return -2;

                count = count * 10 + digit;
            }
            else if (buf[i] == ';' && count > 0)
            {

                // Restore repeated characters.
                memset(output, ch, sizeof(output));

                while (count > 0)
                {

                    chunk = count > (int)sizeof(output) ? (int)sizeof(output) : count;

                    if (write_all(out_fd, output, chunk) < 0)
                        return -1;

                    count -= chunk;
                }

                state = 0;
            }
            else
            {
                return -2;
            }
        }
    }

    if (n < 0)
        return -1;

    // Incomplete record.
    if (state != 0)
        return -2;

    return 0;
}
//!!Change 26!!
int main(int argc, char *argv[])
{
    int in_fd, out_fd, rc, encode;
    char *out_name;
    struct stat st;

    // Check arguments.
    if (argc != 3)
    {
        printf(2, "usage: rle encode|decode input_file\n");
        exit();
    }

    // Determine operation.
    if (strcmp(argv[1], "encode") == 0)
    {
        encode = 1;
        out_name = "encoded.txt";
    }
    else if (strcmp(argv[1], "decode") == 0)
    {
        encode = 0;
        out_name = "decoded.txt";
    }
    else
    {
        printf(2, "rle: invalid mode\n");
        exit();
    }

    // Do not overwrite the input file.
    if (strcmp(argv[2], out_name) == 0)
    {
        printf(2, "rle: input and output must be different\n");
        exit();
    }

    // Open input.
    in_fd = open(argv[2], O_RDONLY);

    if (in_fd < 0)
    {
        printf(2, "rle: cannot open %s\n", argv[2]);
        exit();
    }

    // Replace previous output if it exists.
    if (stat(out_name, &st) == 0)
    {

        if (st.type != T_FILE || unlink(out_name) < 0)
        {
            printf(2, "rle: cannot replace %s\n", out_name);
            close(in_fd);
            exit();
        }
    }

    // Create output.
    out_fd = open(out_name, O_CREATE | O_WRONLY);

    if (out_fd < 0)
    {
        printf(2, "rle: cannot create %s\n", out_name);
        close(in_fd);
        exit();
    }

    // Encode or decode.
    if (encode)
        rc = compress(in_fd, out_fd);
    else
        rc = decompress(in_fd, out_fd);

    close(in_fd);
    close(out_fd);

    if (rc != 0)
    {

        // Remove incomplete output.
        unlink(out_name);

        if (rc == -2)
            printf(2, "rle: invalid encoded data\n");
        else
            printf(2, "rle: read/write error\n");
    }

    exit();
}