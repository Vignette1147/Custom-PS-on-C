


#include <stdio.h>
#include <dirent.h>
#include <ctype.h> 
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <signal.h>

typedef struct {
    int pid;
    int ppid;
    char status;
    long mem;
    char name[256];
    char cmd[512];
} ProcInfo;

volatile sig_atomic_t stop_flag = 0;

void handle_sigint(int sig) {
    (void)sig;
    stop_flag = 1;
}

int has_proc(ProcInfo* list, int count, int pid) {
    for (int i = 0; i < count; i++) {
        if (list[i].pid == pid) return 1;
    }
    return 0;
}

void print_tree(ProcInfo* list, int count, int parent_pid, int depth) {
    for (int i = 0; i < count; i++) {
        if (list[i].ppid == parent_pid) {
            for (int d = 0; d < depth; d++) printf("  ");
            if (list[i].status == 'T' || list[i].status == 'Z') {
                printf("%d %s [%c]\n", list[i].pid, list[i].name, list[i].status);
            } else {
                printf("%d %s\n", list[i].pid, list[i].name);
            }
            print_tree(list, count, list[i].pid, depth + 1);
        }
    }
}

int cmp_proc(const void* a, const void* b) {
    const ProcInfo* p1 = (const ProcInfo*)a;
    const ProcInfo* p2 = (const ProcInfo*)b;
    return p1->pid - p2->pid;
}

int main(int argc, char* argv[]) {

    char* filter_states = NULL;
    char* filter_pid = NULL;
    int opt;
    int tree_mode = 0;
    int watch_sec = 0;

    while ((opt = getopt(argc, argv, "s:p:tw:")) != -1) {
        switch (opt) {
            case 's': filter_states = optarg; break;
            case 'p': filter_pid = optarg; break;
            case 't': tree_mode = 1; break;
            case 'w':
                watch_sec = atoi(optarg);
                if (watch_sec <= 0) {
                    fprintf(stderr, "Usage: %s [-s STATES] [-p PID] [-t] [-w SEC]\n", argv[0]);
                    return 2;
                }
                break;
            default:
                fprintf(stderr, "Usage: %s [-s STATES] [-p PID] [-t] [-w SEC]\n", argv[0]);
                return 2;
        }
    }

    if (watch_sec > 0) signal(SIGINT, handle_sigint);

    while (1) { 
        if (watch_sec > 0) printf("\033[H\033[J"); 

        ProcInfo* list = NULL; 
        int count = 0;

        DIR* PROC_FOLDER = opendir("/proc");
        if (PROC_FOLDER == NULL) {
            fprintf(stderr, "НУ КАК МОЖНО БЫЛО СЛОМАТЬ ПАПКУ PROC!?!@?!@?!\n");
            return 1;
        }

        struct dirent* CURR_PROC_INFO;

        while((CURR_PROC_INFO = readdir(PROC_FOLDER)) != NULL) {
            if (!isdigit(CURR_PROC_INFO->d_name[0])) continue;

            char path[512];
            char name[256] = "unknown";

            // краткое имя
            snprintf(path, sizeof(path), "/proc/%s/comm", CURR_PROC_INFO->d_name);
            FILE* proc_name = fopen(path,"r");
            if (proc_name != NULL) {
                fgets(name, sizeof(name),proc_name);
                name[strcspn(name, "\n")] = '\0';
                fclose(proc_name);
            }

            // полное имя
            char CMDLINE[512] = "";
            snprintf(path, sizeof(path), "/proc/%s/cmdline", CURR_PROC_INFO->d_name);
            FILE* proc_FULL = fopen(path,"r");
            if (proc_FULL != NULL) {
                int size_s = fread(CMDLINE, sizeof(char),sizeof(CMDLINE)-1,proc_FULL);
                for(int i = 0; i < size_s;i++) if (CMDLINE[i] == '\0') CMDLINE[i] = ' ';
                CMDLINE[size_s] = '\0';

                if (!size_s) snprintf(CMDLINE,sizeof(CMDLINE),"[%s]",name);
                fclose(proc_FULL);
            }

            // память
            snprintf(path, sizeof(path), "/proc/%s/statm", CURR_PROC_INFO->d_name);
            FILE* proc_mem = fopen(path,"r");
            long mem = 0;
            if (proc_mem != NULL) {
                fscanf(proc_mem, "%*d %ld",&mem);
                mem *= 4;
                fclose(proc_mem);
            }

            // статус процесса
            snprintf(path, sizeof(path), "/proc/%s/stat", CURR_PROC_INFO->d_name);
            FILE* proc_status = fopen(path,"r");
            char status = '?';
            int ppid = 0;
            if (proc_status != NULL) {
                char stat_line[512];
                if (fgets(stat_line, sizeof(stat_line), proc_status) != NULL) {
                    char* p = strrchr(stat_line, ')');
                    if (p != NULL) sscanf(p + 2, "%c %d", &status, &ppid);
                }
                fclose(proc_status); 
            }

            if (!tree_mode) {
                if (filter_pid != NULL && strcmp(CURR_PROC_INFO->d_name, filter_pid) != 0) continue;
                if (filter_states != NULL && strchr(filter_states, status) == NULL) continue;
            }

            ProcInfo* tmp = realloc(list, (count + 1) * sizeof(ProcInfo));
            if (tmp == NULL) {
                fprintf(stderr, "Memory allocation error\n");
                free(list);
                closedir(PROC_FOLDER);
                return 1;
            }
            list = tmp;

            list[count].pid = atoi(CURR_PROC_INFO->d_name);
            list[count].ppid = ppid;
            list[count].status = status;
            list[count].mem = mem;
            strcpy(list[count].name, name);
            strcpy(list[count].cmd, CMDLINE);
            count++;
        }
        closedir(PROC_FOLDER);

        if (!tree_mode && filter_pid != NULL && count == 0) { 
            fprintf(stderr, "Process %s not found\n", filter_pid);
            free(list);
            return 3;
        }

        qsort(list, count, sizeof(ProcInfo), cmp_proc);

        if (tree_mode) { 
            for (int i = 0; i < count; i++) {
                if (list[i].ppid == 0 || !has_proc(list, count, list[i].ppid)) {
                    if (list[i].status == 'T' || list[i].status == 'Z') {
                        printf("%d %s [%c]\n", list[i].pid, list[i].name, list[i].status);
                    } else {
                        printf("%d %s\n", list[i].pid, list[i].name);
                    }
                    print_tree(list, count, list[i].pid, 1);
                }
            }
        } else {

            printf("%7s %7s %-1s %10s %-15s %s\n", "PID", "PPID", "S", "RSS(KiB)", "NAME", "CMD");
            for (int i = 0; i < count; i++) {
                printf("%7d %7d %-1c %10ld %-15.15s %.60s\n", 
                       list[i].pid, list[i].ppid, list[i].status, list[i].mem, list[i].name, list[i].cmd);
            }
            printf("Total: %d\n", count);
        }

        fflush(stdout); 
        free(list);

        if (watch_sec <= 0) break; 

        sleep(watch_sec); 
        if (stop_flag) { 
            fprintf(stderr, "bye\n");
            return 130;
        }
    } 

    return 0;
}


