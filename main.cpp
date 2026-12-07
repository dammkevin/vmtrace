// Kevin Dam

#include <iostream>
#include <unistd.h>
#include <sys/ptrace.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace std;

// returns true if there is a page fault
bool fifo(vector<unsigned long long>& pages,
          unsigned long long page, int max_pages) {

    // check if page is already in memory
    for (int j = 0; j < pages.size(); j++) {
        if (pages[j] == page) {
            return false;
        }
    }

    // remove first page if full
    if (pages.size() >= max_pages) {
        pages.erase(pages.begin());
    }

    pages.push_back(page);
    return true;
}

bool lru(vector<unsigned long long>& pages,
         unsigned long long page, int max_pages) {

    for (int j = 0; j < pages.size(); j++) {
        if (pages[j] == page) {
            // move used page to the back
            pages.erase(pages.begin() + j);
            pages.push_back(page);
            return false;
        }
    }

    // remove least recently used page
    if (pages.size() >= max_pages) {
        pages.erase(pages.begin());
    }

    pages.push_back(page);
    return true;
}

bool clock_policy(vector<unsigned long long>& pages,
                  vector<int>& bits, int& hand,
                  unsigned long long page, int max_pages) {

    for (int j = 0; j < pages.size(); j++) {
        if (pages[j] == page) {
            bits[j] = 1;
            return false;
        }
    }

    // still have room
    if (pages.size() < max_pages) {
        pages.push_back(page);
        bits.push_back(1);
        return true;
    }

    // give pages a second chance
    while (bits[hand] == 1) {
        bits[hand] = 0;
        hand++;

        if (hand == max_pages) {
            hand = 0;
        }
    }

    pages[hand] = page;
    bits[hand] = 1;

    hand++;

    if (hand == max_pages) {
        hand = 0;
    }

    return true;
}

bool lfu(vector<unsigned long long>& pages,
         vector<unsigned long long>& freq,
         unsigned long long page, int max_pages) {

    // add to count if page is already there
    for (int j = 0; j < pages.size(); j++) {
        if (pages[j] == page) {
            freq[j]++;
            return false;
        }
    }

    if (pages.size() >= max_pages) {
        int smallest = 0;

        // find page used the least
        for (int j = 1; j < freq.size(); j++) {
            if (freq[j] < freq[smallest]) {
                smallest = j;
            }
        }

        pages.erase(pages.begin() + smallest);
        freq.erase(freq.begin() + smallest);
    }

    pages.push_back(page);
    freq.push_back(1);

    return true;
}

int main(int argc, char* argv[]) {

    string policy = "fifo";
    int num_pages = 10;
    bool verbose = false;
    bool quiet = false;
    int i = 1;

    // read the options
    while (i < argc) {
        string arg = argv[i];

        if (arg == "-p" && i + 1 < argc) {
            policy = argv[i + 1];
            i += 2;
        }
        else if (arg == "-n" && i + 1 < argc) {
            num_pages = atoi(argv[i + 1]);
            i += 2;
        }
        else if (arg == "-v") {
            verbose = true;
            i++;
        }
        else if (arg == "-q") {
            quiet = true;
            i++;
        }
        else if (arg[0] == '-') {
            cout << "Invalid option" << endl;
            return 1;
        }
        else {
            break;
        }
    }

    if (i >= argc) {
        cout << "No program given" << endl;
        return 1;
    }

    if (num_pages <= 0) {
        cout << "Invalid number of pages" << endl;
        return 1;
    }

    if (policy != "fifo" && policy != "lru" &&
        policy != "clock" && policy != "lfu") {
        cout << "Invalid policy" << endl;
        return 1;
    }

    pid_t ch_pid = fork();

    if (ch_pid == -1) {
        perror("fork");
        return 1;
    }

    if (ch_pid == 0) {
        // tell parent to trace child
        if (ptrace(PTRACE_TRACEME, 0, nullptr, nullptr) == -1) {
            perror("ptrace");
            _exit(1);
        }

        execvp(argv[i], &argv[i]);

        perror("execvp");
        _exit(1);
    }
    else {
        int status;
        struct user_regs_struct regs;
        long page_size = sysconf(_SC_PAGESIZE);

        unsigned long long last_page = -1;
        unsigned long long count = 0;
        unsigned long long faults = 0;

        vector<unsigned long long> pages;
        vector<int> bits;
        vector<unsigned long long> freq;
        int hand = 0;

        // wait for child
        if (waitpid(ch_pid, &status, 0) == -1) {
            perror("waitpid");
            return 1;
        }

        while (WIFSTOPPED(status)) {

            if (ptrace(PTRACE_GETREGS, ch_pid, nullptr, &regs) == -1) {
                perror("GETREGS");
                return 1;
            }

            unsigned long long page_num = regs.rip / page_size;
            count++;

            // check for page fault
            if (policy == "fifo") {
                if (fifo(pages, page_num, num_pages)) {
                    faults++;
                }
            }
            else if (policy == "lru") {
                if (lru(pages, page_num, num_pages)) {
                    faults++;
                }
            }
            else if (policy == "clock") {
                if (clock_policy(pages, bits, hand, page_num, num_pages)) {
                    faults++;
                }
            }
            else if (policy == "lfu") {
                if (lfu(pages, freq, page_num, num_pages)) {
                    faults++;
                }
            }

            if (!quiet) {
                if (page_num != last_page || verbose) {
                    cout << "[" << count << "/" << faults << "]";
                    cout << " At: " << hex << regs.rip << dec;

                    if (page_num != last_page) {
                        cout << " Page: " << page_num;
                    }

                    cout << endl;
                }
            }

            last_page = page_num;

            // go to next instruction
            if (ptrace(PTRACE_SINGLESTEP, ch_pid, nullptr, nullptr) == -1) {
                perror("SINGLESTEP");
                return 1;
            }

            if (waitpid(ch_pid, &status, 0) == -1) {
                perror("waitpid");
                return 1;
            }
        }

        cout << "Policy: " << policy << endl;
        cout << "Pages: " << num_pages << endl;
        cout << "Instructions: " << count << endl;
        cout << "Page faults: " << faults << endl;
    }

    return 0;
}

