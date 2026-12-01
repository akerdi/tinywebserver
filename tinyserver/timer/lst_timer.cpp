#include "lst_timer.h"

#include <time.h>
#include <iostream>

sort_timer_lst::sort_timer_lst() {
    head = tail = NULL;
}

sort_timer_lst::~sort_timer_lst() {
    timer_item* tmp = head;
    while (tmp) {
        head = tmp->next;
        delete tmp;
        tmp = head;
    }
}
void sort_timer_lst::add_timer(timer_item* timer) {
    if (!timer) return;
    if (!head) {
        head = tail = timer;
        return;
    }
    if (timer->expire < head->expire) {
        head->prev = timer;
        timer->next = head;
        head = timer;
        return;
    }
    add_timer(timer, head);
}

void sort_timer_lst::add_timer(timer_item* timer, timer_item* lst_head) {
    timer_item* tmp = head->next;
    while (tmp) {
        if (timer->expire < tmp->expire) {
            timer_item* prev = tmp->prev;
            prev->next = timer;
            timer->prev = prev;
            timer->next = tmp;
            tmp->prev = timer;
            break;
        }
        tmp = tmp->next;
    }
    // 说明当前仅有head, 后边为空
    // timer 加进来, 就变为tail
    if (!tmp) {
        lst_head->next = timer;
        timer->prev = lst_head;
        timer->next = NULL;
        tail = timer;
    }
}

void sort_timer_lst::deal_timer(timer_item* timer) {
    if (!timer) return;
    if (timer == head && timer == tail) {
        delete timer;
        head = tail = NULL;
        return;
    }
    if (timer == head) {
        head = timer->next;
        head->prev = NULL;
        delete timer;
        return;
    }
    if (timer == tail) {
        tail = tail->prev;
        tail->next = NULL;
        delete timer;
        return;
    }
    timer->prev->next = timer->next;
    timer->next->prev = timer->prev;
    delete timer;
}

void sort_timer_lst::adjust_timer(timer_item* timer) {
    if (!timer) return;
    timer_item* tmp = timer->next;
    // 如果更晚expire 节点为空, 或者就是更晚
    // 那就没必要adjust
    if (!tmp || (timer->expire < tmp->expire)) {
        return;
    }
    // 判别是否timer == head
    if (timer == head) {
        timer->next = NULL;
        tmp->prev = NULL;
        head = tmp;
        add_timer(timer, head);    
    } else {
        // 说明是中间节点timer
        // 抽出该head, 重新add_timer 来adjust
        timer->next->prev = timer->prev;
        timer->prev->next = timer->next;
        add_timer(timer, timer->next);
    }
}

void sort_timer_lst::tick() {
    if (!head) return;
    time_t t = time(NULL);
    timer_item* tmp = head;
    while (tmp) {
        // 当前时间小于tmp 超时时间 - 停止
        if (t < tmp->expire) break;


        std::cout << "start to make a timeout" << std::endl;
        tmp->cb_func(tmp->user_data);
        head = tmp->next;
        if (head) {
            head->prev = NULL;
        }
        delete tmp;
        tmp = head;
    }
}
