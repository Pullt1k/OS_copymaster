#include <stdbool.h>
#include "copymaster.h"

static inline ssize_t min_bytes(ssize_t rem, ssize_t bytes, int opt);
static void error_with_flag(struct CopymasterOptions *cpm_options);
static void dump_msg(unsigned char* data, size_t data_len);

int main(int argc, char* argv[])
{
    struct CopymasterOptions cpm_options = ParseCopymasterOptions(argc, argv);

    /* Detecting possible flag collisions */
    if (detect_flag_collision(&cpm_options) < 0)
    {
        fprintf(stderr, "%s\n", ERR_FLAG_CONFLICT);
        return RET_FLAG_COLLISION;
    }

    if (cpm_options.create == 1 && access(cpm_options.outfile, F_OK) == 0)
        FatalError('c', ERR_FILE_EXISTS, RET_CREATE);

    if (cpm_options.create == 1 && cpm_options.create_mode > MAX_FILE_RIGHTS)
        FatalError('c', ERR_BAD_MODE, RET_CREATE);

    if (cpm_options.overwrite == 1 && access(cpm_options.outfile, F_OK) != 0)
        FatalError('o', ERR_FILE_DOESNT_EXIST, RET_OVERWRITE);

    if (cpm_options.append == 1 && access(cpm_options.outfile, F_OK) != 0)
        FatalError('a', ERR_FILE_DOESNT_EXIST, RET_APPEND);

    if (cpm_options.chmod == 1 && cpm_options.chmod_mode > MAX_FILE_RIGHTS)
        FatalError('m', ERR_BAD_MODE, RET_CHMOD);

    if (cpm_options.inode == 1)
    {
        if (strchr(cpm_options.infile, '.') != NULL)
            FatalError('i', ERR_FILE_NOT_GENERIC, RET_INODE);

        /* Check for correct inode */
        struct stat stat_res = {0};
        if (stat(cpm_options.infile, &stat_res) < 0)
            FatalError('i', ERR_OTHER, RET_INODE);
#ifdef DEBUG
        printf("inode: %ld\ngiven inode: %ld\n", stat_res.st_ino, cpm_options.inode_number);
#endif
        if (cpm_options.inode_number != stat_res.st_ino)
            FatalError('i', ERR_BAD_INODE, RET_INODE);
    }

    if (cpm_options.link == 1)
    {
        if (access(cpm_options.infile, F_OK) != 0)
            FatalError('l', ERR_FILE_DOESNT_EXIST, RET_LINK);

        if (access(cpm_options.outfile, F_OK) == 0)
            FatalError('l', ERR_FILE_EXISTS, RET_LINK);

        if (link(cpm_options.infile, cpm_options.outfile) < 0)
            FatalError('l', ERR_OTHER, RET_LINK);

        return 0;
    }

    if (cpm_options.truncate == 1 && cpm_options.truncate_size < 0)
        FatalError('t', ERR_NEGAT_SIZE, RET_TRUNC);

    if (cpm_options.umask == 1 && set_umask(&cpm_options) < 0)
        FatalError('u', ERR_OTHER, RET_UMASK);

    if (cpm_options.sparse == 1 && access(cpm_options.outfile, F_OK) == 0)
        FatalError('s', ERR_FILE_EXISTS, RET_SPARSE);

    // Kopirovanie suborov

    if (cpm_options.sparse == 1)
        return copy_sparse(&cpm_options);

    if (cpm_options.link == 0 && cpm_options.directory == 0 && copy_file(&cpm_options) < 0)
        FatalError('B', ERR_OTHER, 1);

    // Vypis adresara

    if (cpm_options.directory == 1 && print_directory(&cpm_options) < 0)
        FatalError('D', ERR_OTHER, RET_DIR);
    
    // Osetrenie prepinacov po kopirovani

    if (cpm_options.chmod == 1)
    {
        if (chmod(cpm_options.outfile, cpm_options.chmod_mode) < 0)
        {
            FatalError('m', ERR_OTHER, RET_CHMOD);
        }
    }

    if (cpm_options.delete_opt == 1)
    {
        /* Checking for extentions, if not found, file is simple and can be deleted */
        if (strrchr(cpm_options.infile, '.') != NULL)
        {
            FatalError('d', ERR_FILE_NOT_DELETED, RET_DELETE);
        }
        if (remove(cpm_options.infile) < 0)
        {
            FatalError('d', ERR_FILE_NOT_DELETED, RET_DELETE);
        }
    }

    if (cpm_options.truncate == 1 && truncate(cpm_options.infile, cpm_options.truncate_size) < 0)
        FatalError('t', ERR_OTHER, RET_TRUNC);

    return 0;
}

int copy_file(struct CopymasterOptions *cpm_options)
{
    if (cpm_options == NULL)
        return -1;

    /* Getting the infile file descriptor */

    int infile_fd = open(cpm_options->infile, O_RDONLY);
    if (infile_fd < 0)
        error_with_flag(cpm_options);
    if (cpm_options->lseek == 1 &&
        lseek(infile_fd, get_offset(cpm_options, 1), SEEK_SET) < 0)
        FatalError('l', ERR_BAD_POS_IN, RET_SEEK);

    /* Getting the outfile file descriptor*/

    int outfile_fd = open_outfile(cpm_options);
    if (outfile_fd < 0)
        error_with_flag(cpm_options);

    if (cpm_options->lseek == 1 &&
        lseek(outfile_fd, get_offset(cpm_options, 2), cpm_options->lseek_options.x) < 0)
        FatalError('l', ERR_BAD_POS_OUT, RET_SEEK);

    /* Setting the speed of the copying */

    uint16_t speed = set_copy_speed(cpm_options);
    ssize_t bytes = 0;
    ssize_t remaining_bytes = 0;
    if (cpm_options->lseek == 1)
        remaining_bytes = cpm_options->lseek_options.num;

    char *buff = calloc(speed, sizeof(char));
    if (buff == NULL || speed == 0)
        return -1;

    ssize_t bytes_to_write;

    /* Copying the contents of a file */

    while ((bytes = read(infile_fd, buff, speed)) > 0)
    {
        if (bytes < 0)
            FatalError('B', ERR_OTHER, RET_NO_FLAGS);

        bytes_to_write = min_bytes(remaining_bytes, bytes, cpm_options->lseek);
        if (cpm_options->lseek == 1)
            remaining_bytes -= bytes_to_write;

        write(outfile_fd, buff, bytes_to_write);

        if (remaining_bytes <= 0 && cpm_options->lseek == 1)
            break;
    }

    /* Cleaning up */

    close(infile_fd);
    close(outfile_fd);
    free(buff);

    return EXIT_SUCCESS;
}

uint16_t set_copy_speed(struct CopymasterOptions *cpm_options)
{
    if (cpm_options == NULL)
        return 0;

    if (cpm_options->fast)
        return COPY_SPEED_FAST;
    else if (cpm_options->slow)
    {
        return COPY_SPEED_SLOW;
    } else return COPY_SPEED_DEF;
}

int open_outfile(struct CopymasterOptions *cmp_options)
{
    if (cmp_options == NULL)
        return -1;

    /* Getting the stats of infile, used in case of default creation of file */

    struct stat stat_res = {0};
    if(stat(cmp_options->infile, &stat_res) < 0)
        return -1;

    if (cmp_options->create == 1)
    
    /* Used if the --create flag was used, using the custom file rights*/
        return open(cmp_options->outfile, get_open_flags(cmp_options), cmp_options->create_mode);
    else if (cmp_options->append == 1 || cmp_options->overwrite == 1)

    /* Used if eighter append or overwrite flags are set*/
        return open(cmp_options->outfile, get_open_flags(cmp_options));

    /* This part is used if no special opening procedure is required*/
    else if (access(cmp_options->outfile, F_OK) == 0)
    /* Open existing file */
        return open(cmp_options->outfile, get_open_flags(cmp_options));
    else
    /* Open new file, setting the rights same as infiles's */
        return open(cmp_options->outfile, get_open_flags(cmp_options), stat_res.st_mode);

}

int get_open_flags(struct CopymasterOptions *cpm_options)
{
    if (cpm_options == NULL)
        return -1;

    int bitmask = 0;

    /* We want to read or write */
    bitmask |= O_RDWR;

    if (cpm_options->append == 1)
    /* If append flag is set */
        bitmask |= O_APPEND;
    else if (cpm_options->lseek == 0)
    /* If overwrite flag is set */
        bitmask |= O_TRUNC;

    if (access(cpm_options->outfile, F_OK) != 0)
    /* If outfile doesn't exist*/
        bitmask |= O_CREAT;

    return bitmask;
}


off_t get_offset(struct CopymasterOptions *cpm_options, int pos)
{
    if (cpm_options == NULL || pos < 1 || pos > 2)
        FatalError('l', ERR_OTHER, RET_SEEK);

    if (cpm_options->lseek == 0)
        return 0;
    else
        return (pos == 1) ? cpm_options->lseek_options.pos1 : cpm_options->lseek_options.pos2;

}

static inline ssize_t min_bytes(ssize_t rem, ssize_t bytes, int opt)
{
    return (opt == 1 && rem < bytes) ? rem : bytes;
}

void FatalError(char c, const char* msg, int exit_status)
{
    fprintf(stderr, "%c:%d\n", c, errno);
    fprintf(stderr, "%c:%s\n", c, strerror(errno));
    fprintf(stderr, "%c:%s\n", c, msg);
    exit(exit_status);
}

int print_directory(struct CopymasterOptions* cpm_options)
{
    if (cpm_options == NULL)
        FatalError('D', ERR_OTHER, RET_DIR);

    DIR *current_directory = opendir(cpm_options->infile);
    if (current_directory == NULL)
        FatalError('D', ERR_NOT_A_DIR, RET_DIR);

    struct stat stat_res;
    char buff[100];
    memset(buff, 0x00, 100);
    char *path;
    FILE *out_file = fopen(cpm_options->outfile, (cpm_options->append == 1) ? "a" : "w");
    if (out_file == NULL)
        FatalError('D', ERR_DIR_OUT, RET_DIR);

    struct dirent *dir;
    
    while ((dir = readdir(current_directory)) != NULL)
    {
        if (strcmp(".", dir->d_name) == 0 || strcmp("..", dir->d_name) == 0)
            continue;

        path = calloc(strlen(cpm_options->infile) + strlen(dir->d_name) + 2, 1);
        if (path == NULL)
            FatalError('D', ERR_OTHER, RET_DIR);

        strcpy(path, cpm_options->infile);
        strcat(path, "/");
        strcat(path, dir->d_name);

        if (stat(path, &stat_res) < 0)
        {
            free(path);
            FatalError('D', ERR_OTHER, RET_DIR);
        }

        struct tm *info;
        info = localtime(&stat_res.st_mtime);

        strftime(buff, 100, "%d-%m-%Y", info);
        fprintf(out_file, (S_ISDIR(stat_res.st_mode)) ? "d" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IRUSR) ? "r" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IWUSR) ? "w" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IXUSR) ? "x" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IRGRP) ? "r" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IWGRP) ? "w" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IXGRP) ? "x" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IROTH) ? "r" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IWOTH) ? "w" : "-");
        fprintf(out_file, (stat_res.st_mode & S_IXOTH) ? "x" : "-");
        fprintf(out_file, " %ld %d %d %ld %s %s\n", stat_res.st_nlink,
                                                    stat_res.st_uid,
                                                    stat_res.st_gid,
                                                    stat_res.st_size,
                                                    buff,
                                                    dir->d_name);
        free(path);
    }
    closedir(current_directory);
    fclose (out_file);

    return 0;
}

int set_umask(struct CopymasterOptions *cpm_options)
{
    if (cpm_options == NULL)
        return -1;

    /* Check for bad mask settings */
    char c;
    
    for (size_t i = 0; i < 9; i++)
    {
        c =  cpm_options->umask_options[i][0];

        /* End of umask list setting */
        if (c == 0x00)
            break;

        if (c != 'u' && c != 'g' && c != 'o')
            FatalError('u', ERR_BAD_MASK, RET_UMASK);

        c = cpm_options->umask_options[i][1];
        if (c != '-' && c != '+')
            FatalError('u', ERR_BAD_MASK, RET_UMASK);

        c = cpm_options->umask_options[i][2];
        if (c != 'r' && c != 'w' && c != 'x')
            FatalError('u', ERR_BAD_MASK, RET_UMASK);
    }

    /* Getting the current mask */
    mode_t umask_arg = umask(MAX_FILE_RIGHTS);
    umask(umask_arg);
#ifdef DEBUG
    printf("umask current: %o\n", umask_arg);
    //printf("umask new: %o\n", );
    printf("umask arg: %o\n", umask_arg);
#endif

    int add_bool;
    char u, r;

    for (size_t i = 0; i < 9; i++)
    {
        /* Reached end of umask options list */
        if (cpm_options->umask_options[i][0] == 0x00)
            break;

        /* Getting variables for macros, in macros declaration more information */
        u = cpm_options->umask_options[i][0];
        r = cpm_options->umask_options[i][2];
        add_bool = (cpm_options->umask_options[i][1] == '+');

#ifdef DEBUG
        printf("umask arg before itteration %ld: %4o \t%s\n", i, umask_arg, cpm_options->umask_options[i]);
#endif

        SET_UMASK_BIT('u', 'r', S_IRUSR);
        SET_UMASK_BIT('u', 'w', S_IWUSR);
        SET_UMASK_BIT('u', 'x', S_IXUSR);

        SET_UMASK_BIT('g', 'r', S_IRGRP);
        SET_UMASK_BIT('g', 'w', S_IWGRP);
        SET_UMASK_BIT('g', 'x', S_IXGRP);

        SET_UMASK_BIT('o', 'r', S_IROTH);
        SET_UMASK_BIT('o', 'w', S_IWOTH);
        SET_UMASK_BIT('o', 'x', S_IXOTH);
    }

#ifdef DEBUG
    printf("umask_arg pre mask set: %o \n", umask_arg);
#endif

    /* Setting the mask */
    umask(umask_arg);

    return 0;
}

int copy_sparse(struct CopymasterOptions *options)
{
    int infile_fd = open(options->infile, O_RDWR);
    int outfile_fd = open(options->outfile, O_RDWR | O_CREAT, 0666);

    struct stat stat_res;

    if (infile_fd < 0 || outfile_fd < 0 || stat(options->infile, &stat_res) < 0)
        FatalError('s', ERR_OTHER, RET_SPARSE);

    ftruncate(outfile_fd, stat_res.st_size);

    int size = 4096;

    unsigned char buff[size + 1];
    memset(buff, 0x00, size + 1);
    char tmp[2];
    tmp[1] = 0x00;

    ssize_t ret = 0;
    off_t out_off = 0;
    
    while ((ret = read(infile_fd, buff, size)) > 0)
    {

        for (int i = 0; i < ret; i++)
        {
            if (buff[i] == 0x00)
                continue;

            tmp[0] = buff[i];
            if (lseek(outfile_fd, out_off + i, SEEK_SET) < 0)
                FatalError('s', ERR_OTHER, RET_SPARSE);
            if (write(outfile_fd, tmp, 1) < 0)
                FatalError('s', ERR_OTHER, RET_SPARSE);
        }

        memset(buff, 0x00, size);
        out_off += ret;
    }

    close(infile_fd);
    close(outfile_fd);

    return 0;
}




void PrintCopymasterOptions(struct CopymasterOptions* cpm_options)
{
    if (cpm_options == 0)
        return;

    printf("infile:        %s\n", cpm_options->infile);
    printf("outfile:       %s\n", cpm_options->outfile);

    printf("fast:          %d\n", cpm_options->fast);
    printf("slow:          %d\n", cpm_options->slow);
    printf("create:        %d\n", cpm_options->create);
    printf("create_mode:   %o\n", (unsigned int)cpm_options->create_mode);
    printf("overwrite:     %d\n", cpm_options->overwrite);
    printf("append:        %d\n", cpm_options->append);
    printf("lseek:         %d\n", cpm_options->lseek);

    printf("lseek_options.x:    %d\n", cpm_options->lseek_options.x);
    printf("lseek_options.pos1: %ld\n", cpm_options->lseek_options.pos1);
    printf("lseek_options.pos2: %ld\n", cpm_options->lseek_options.pos2);
    printf("lseek_options.num:  %lu\n", cpm_options->lseek_options.num);

    printf("directory:     %d\n", cpm_options->directory);
    printf("delete_opt:    %d\n", cpm_options->delete_opt);
    printf("chmod:         %d\n", cpm_options->chmod);
    printf("chmod_mode:    %o\n", (unsigned int)cpm_options->chmod_mode);
    printf("inode:         %d\n", cpm_options->inode);
    printf("inode_number:  %lu\n", cpm_options->inode_number);

    printf("umask:\t%d\n", cpm_options->umask);
    for(unsigned int i=0; i<kUMASK_OPTIONS_MAX_SZ; ++i)
    {
        if (cpm_options->umask_options[i][0] == 0)
        {
            // Koniec zoznamu nastaveni umask
            break;
        }
        printf("umask_options[%u]: %s\n", i, cpm_options->umask_options[i]);
    }

    printf("link:          %d\n", cpm_options->link);
    printf("truncate:      %d\n", cpm_options->truncate);
    printf("truncate_size: %ld\n", cpm_options->truncate_size);
    printf("sparse:        %d\n", cpm_options->sparse);
    puts("------------------");
}

static void error_with_flag(struct CopymasterOptions *cpm_options)
{
    if (cpm_options == NULL)
        FatalError('B', ERR_OTHER, RET_NO_FLAGS);

    if (cpm_options->append == 1)
        FatalError('a', ERR_OTHER, RET_APPEND);
    if (cpm_options->overwrite == 1)
        FatalError('o', ERR_OTHER, RET_OVERWRITE);

    FatalError('B', ERR_OTHER, RET_NO_FLAGS);
}

static void dump_msg(unsigned char* data, size_t data_len)
{
#ifdef DEBUG
    printf("Dumping %ld bytes of data:\n", data_len);
    
    unsigned char buff[17] = "................";
    unsigned char c;
    
    for (size_t i = 0; i < data_len; i++)
    {
        c = data[i];
        printf("%02x ", c);
        if (c >= 0x20 && c < 0x7F)
            buff[i%16] = c;
        if ((i+1)%16 == 0) {
            printf("     ");
            for (size_t j = 0; j < 16; j++)
                printf("%c", buff[j]);
            puts(" ");
            memset(buff, 0x2E, 17);
        }
    }
    
    puts(" ");
#endif
}