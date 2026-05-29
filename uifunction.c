#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "inc/hw_memmap.h"
#include "driverlib/uart.h"
#include "JLX12864.h"

#define KEY_NONE      0
#define KEY_INC       2
#define KEY_UP        4
#define KEY_ENTER     5
#define KEY_DOWN      6
#define KEY_DEC       8

extern volatile uint8_t ui_key_event;
extern uint8_t NOKEY_clock10s_flag;
extern uint8_t NOKEY_clock5s_flag;      // 原工程中实际作为2s提示页返回标志使用
extern uint16_t clock2s;
extern uint16_t clock10s;
extern uint32_t g_ui32MeasuredFreq;     // Hz
extern uint32_t g_FM_freq;              // xxx.x MHz, e.g. 996 means 99.6MHz
extern char g_FM_ATCmd[30];
extern void make_fm_cmd(uint32_t f);
extern void UARTStringPut(uint32_t ui32Base, const char *cMessage);

extern volatile uint8_t g_music_mode;
extern volatile uint8_t g_music_mute;
void MusicModeEnter(void);
void MusicModeExit(void);
void MusicMuteToggle(void);

struct struct_act {
    unsigned char num;
    unsigned char *str[20];
    unsigned char x[20], y[20], inverse[20];
} a[8];
struct struct_act *act[8];

unsigned int ui_state = 0;

unsigned char tempDisplay[6] = " 00.0";

unsigned char a0_s0[] = "\xce\xc2\xb6\xc8:";       // 温度:
unsigned char a0_s1[] = "\xa1\xe6";                 // ℃
unsigned char a0_s2[] = "\xc9\xe8\xd6\xc3";        // 设置
unsigned char a0_s3[] = "\xc0\xd6\xc7\xfa";        // 乐曲

unsigned char a1_s0[] = "\xd4\xd8\xc6\xb5:";       // 载频:
unsigned char a1_s1[] = "0";
unsigned char a1_s2[] = "9";
unsigned char a1_s3[] = "9";
unsigned char a1_s4[] = ".";
unsigned char a1_s5[] = "6";
unsigned char a1_s6[] = "MHz";
unsigned char a1_s7[] = "\xc8\xa1\xcf\xfb";        // 取消
unsigned char a1_s8[] = "\xc8\xb7\xb6\xa8";        // 确定
unsigned char a2_s0[] = "\xd4\xd8\xc6\xb5\xb3\xac\xb7\xb6\xce\xa7!"; // 载频超范围!
unsigned char a3_s0[] = "\xd4\xd8\xc6\xb5\xc9\xe8\xd6\xc3\xb3\xc9\xb9\xa6!"; // 载频设置成功!

unsigned char a4_s0[] = "\xc0\xd6\xc7\xfa\xc4\xa3\xca\xbd"; // 乐曲模式
unsigned char a4_s3[] = "\xbe\xb2\xd2\xf4:";                 // 静音:
unsigned char musicMuteDisplay[6] = "\xb9\xd8";              // 关
unsigned char a4_s5[] = "\xb7\xb5\xbb\xd8";                  // 返回

int tempfreq_hundred = 0, tempfreq_ten = 9, tempfreq_one = 9, tempfreq_tenth = 6;
int freq_hundred = 0, freq_ten = 9, freq_one = 9, freq_tenth = 6;

static void ui_clear_inverse(unsigned int page)
{
    unsigned int i;
    if (page >= 8 || act[page] == 0) return;
    for (i = 0; i < act[page]->num; i++) act[page]->inverse[i] = 0;
}

static void ui_clear_all_inverse(void)
{
    unsigned int i;
    for (i = 0; i < 8; i++) ui_clear_inverse(i);
}

static void ui_clear_time_flags(void)
{
    NOKEY_clock5s_flag = 0;
    NOKEY_clock10s_flag = 0;
    clock2s = 0;
    clock10s = 0;
}

static void update_freq_strings(void)
{
    a1_s1[0] = tempfreq_hundred + '0';
    a1_s2[0] = tempfreq_ten + '0';
    a1_s3[0] = tempfreq_one + '0';
    a1_s5[0] = tempfreq_tenth + '0';
}

static void load_committed_freq_to_temp(void)
{
    tempfreq_hundred = freq_hundred;
    tempfreq_ten = freq_ten;
    tempfreq_one = freq_one;
    tempfreq_tenth = freq_tenth;
    update_freq_strings();
}

// 从g_FM_freq同步到freq_*变量（hundred/ten/one/tenth）
static void sync_g_FM_freq_to_freq_vars(void)
{
    uint32_t f = g_FM_freq; // f是xxx.xMHz的10倍值（如996表示99.6MHz）
    // 分解频率各位：百位(0-1)、十位(0-9)、个位(0-9)、十分位(0-9)
    freq_hundred = (f / 1000) % 10;
    freq_ten     = (f / 100) % 10;
    freq_one     = (f / 10) % 10;
    freq_tenth   = f % 10;
}

void ui_refresh_home_values(void)
{
    uint32_t f = g_ui32MeasuredFreq;
    uint32_t t = 0;

    if (f >= 300) t = ((f - 300) * 100 + 462) / 925;   // 四舍五入到0.1℃

    tempDisplay[0] = ' ';
    tempDisplay[1] = (t / 100) % 10 + '0';
    tempDisplay[2] = (t / 10) % 10 + '0';
    tempDisplay[4] = t % 10 + '0';

    // 只允许首页自动刷新实时数据，避免在菜单/提示页中把屏幕刷乱。
    if (ui_state == 0) {
        display_GB2312_string(1, (7-1)*8+1, tempDisplay, 0);
    }
}

static void update_music_strings(void)
{
    if (g_music_mute) {
        strcpy((char *)musicMuteDisplay, "\xbf\xaa");            // 开
    } else {
        strcpy((char *)musicMuteDisplay, "\xb9\xd8");            // 关
    }
}

void display_ui_act(unsigned int i)
{
    unsigned int j;
    if (i == 4) update_music_strings();
    clear_screen();
    for (j = 0; j < act[i]->num; j++) {
        display_GB2312_string(act[i]->x[j], (act[i]->y[j]-1)*8+1,
                              act[i]->str[j], act[i]->inverse[j]);
    }
}

/* 局部刷新单个显示项：用于同一页面内移动反白/修改数字，避免整屏清白闪烁 */
static void ui_draw_item(unsigned int page, unsigned int idx)
{
    if (page >= 8 || act[page] == 0 || idx >= act[page]->num) return;
    display_GB2312_string(act[page]->x[idx], (act[page]->y[idx]-1)*8+1,
                          act[page]->str[idx], act[page]->inverse[idx]);
}

/* 同一页面内移动反白：只刷新旧项和新项，不调用clear_screen */
static void ui_select_item(unsigned int page, unsigned int old_idx, unsigned int new_idx, unsigned int new_state)
{
    ui_clear_time_flags();
    if (page >= 8 || act[page] == 0) return;

    if (old_idx < act[page]->num) {
        act[page]->inverse[old_idx] = 0;
        ui_draw_item(page, old_idx);
    }
    if (new_idx < act[page]->num) {
        act[page]->inverse[new_idx] = 1;
        ui_draw_item(page, new_idx);
    }
    ui_state = new_state;
}

static unsigned int ui_freq_state_to_idx(unsigned int state)
{
    switch (state) {
        case 101: return 1;
        case 102: return 2;
        case 103: return 3;
        case 105: return 5;
        case 107: return 7;
        case 108: return 8;
        default:  return 1;
    }
}

/* 首页进入“设置”选择态：只把“设置”反白，不重画整屏 */
static void ui_enter_home_select(unsigned int idx, unsigned int new_state)
{
    ui_clear_all_inverse();
    ui_clear_time_flags();
    if (act[0] != 0 && idx < act[0]->num) {
        act[0]->inverse[idx] = 1;
        ui_draw_item(0, idx);
    }
    ui_state = new_state;
}

static void ui_goto(unsigned int new_state)
{
    ui_clear_all_inverse();
    ui_clear_time_flags();

    switch (new_state) {
        case 0:
            ui_state = 0;
            display_ui_act(0);
            ui_refresh_home_values();
            break;

        case 1:
            act[0]->inverse[3] = 1;
            ui_state = 1;
            display_ui_act(0);
            break;

        case 2:
            act[0]->inverse[4] = 1;
            ui_state = 2;
            display_ui_act(0);
            break;

        case 101:
            act[1]->inverse[1] = 1;
            ui_state = 101;
            display_ui_act(1);
            break;

        case 102:
            act[1]->inverse[2] = 1;
            ui_state = 102;
            display_ui_act(1);
            break;

        case 103:
            act[1]->inverse[3] = 1;
            ui_state = 103;
            display_ui_act(1);
            break;

        case 105:
            act[1]->inverse[5] = 1;
            ui_state = 105;
            display_ui_act(1);
            break;

        case 107:
            act[1]->inverse[7] = 1;
            ui_state = 107;
            display_ui_act(1);
            break;

        case 108:
            act[1]->inverse[8] = 1;
            ui_state = 108;
            display_ui_act(1);
            break;

        case 200:
            ui_state = 200;
            display_ui_act(2);
            break;

        case 300:
            ui_state = 300;
            display_ui_act(3);
            break;

        case 400:
            update_music_strings();
            act[4]->inverse[2] = 1;   // 默认选中“静音”当前值
            ui_state = 400;
            display_ui_act(4);
            break;

        case 401:
            update_music_strings();
            act[4]->inverse[3] = 1;   // 选中“返回”
            ui_state = 401;
            display_ui_act(4);
            break;

        default:
            ui_state = 0;
            display_ui_act(0);
            break;
    }
}

static void change_digit(int *d, unsigned char *s, int delta, unsigned int keep_state)
{
    unsigned int idx;

    ui_clear_time_flags();
    *d += delta;
    if (*d > 9) *d = 0;
    if (*d < 0) *d = 9;
    s[0] = *d + '0';

    idx = ui_freq_state_to_idx(keep_state);
    ui_draw_item(1, idx);
    ui_state = keep_state;
}

void initial_act(void)
{
    unsigned int i, j;

    /* 开机先清屏，并清空全部状态/反白/按键事件，避免LCD残留导致“温”字短暂反白 */
    clear_screen();
    ui_state = 0;
    ui_key_event = KEY_NONE;
    ui_clear_time_flags();

    for (i = 0; i < 8; i++) {
        act[i] = 0;
        a[i].num = 0;
        for (j = 0; j < 20; j++) {
            a[i].str[j] = 0;
            a[i].x[j] = 0;
            a[i].y[j] = 0;
            a[i].inverse[j] = 0;
        }
    }

    a[0].num = 5;
    a[0].str[0]=a0_s0;       a[0].x[0]=1; a[0].y[0]=1;  a[0].inverse[0]=0;
    a[0].str[1]=tempDisplay; a[0].x[1]=1; a[0].y[1]=7;  a[0].inverse[1]=0;
    a[0].str[2]=a0_s1;       a[0].x[2]=1; a[0].y[2]=12; a[0].inverse[2]=0;
    a[0].str[3]=a0_s3;       a[0].x[3]=7; a[0].y[3]=1;  a[0].inverse[3]=0;
    a[0].str[4]=a0_s2;       a[0].x[4]=7; a[0].y[4]=10; a[0].inverse[4]=0;
    act[0] = &a[0];

    a[1].num = 9;
    a[1].str[0]=a1_s0; a[1].x[0]=1; a[1].y[0]=1;  a[1].inverse[0]=0;
    a[1].str[1]=a1_s1; a[1].x[1]=1; a[1].y[1]=6;  a[1].inverse[1]=0;
    a[1].str[2]=a1_s2; a[1].x[2]=1; a[1].y[2]=7;  a[1].inverse[2]=0;
    a[1].str[3]=a1_s3; a[1].x[3]=1; a[1].y[3]=8;  a[1].inverse[3]=0;
    a[1].str[4]=a1_s4; a[1].x[4]=1; a[1].y[4]=9;  a[1].inverse[4]=0;
    a[1].str[5]=a1_s5; a[1].x[5]=1; a[1].y[5]=10; a[1].inverse[5]=0;
    a[1].str[6]=a1_s6; a[1].x[6]=1; a[1].y[6]=11; a[1].inverse[6]=0;
    a[1].str[7]=a1_s7; a[1].x[7]=7; a[1].y[7]=1;  a[1].inverse[7]=0;
    a[1].str[8]=a1_s8; a[1].x[8]=7; a[1].y[8]=13; a[1].inverse[8]=0;
    act[1] = &a[1];

    a[2].num=1;
    a[2].str[0]=a2_s0; a[2].x[0]=4; a[2].y[0]=3; a[2].inverse[0]=0;
    act[2]=&a[2];

    a[3].num=1;
    a[3].str[0]=a3_s0; a[3].x[0]=4; a[3].y[0]=3; a[3].inverse[0]=0;
    act[3]=&a[3];

    /*
     * 接收端乐曲页：
     * 不再设置速度项。
     * 只保留：乐曲模式 / 静音 / 返回。
     */
    update_music_strings();
    a[4].num=4;
    a[4].str[0]=a4_s0;             a[4].x[0]=1; a[4].y[0]=4;  a[4].inverse[0]=0;
    a[4].str[1]=a4_s3;             a[4].x[1]=3; a[4].y[1]=1;  a[4].inverse[1]=0;
    a[4].str[2]=musicMuteDisplay;  a[4].x[2]=3; a[4].y[2]=8;  a[4].inverse[2]=0;
    a[4].str[3]=a4_s5;             a[4].x[3]=7; a[4].y[3]=6;  a[4].inverse[3]=0;
    act[4]=&a[4];

    // 新增：先同步g_FM_freq到freq_*，再加载到tempfreq_*
    sync_g_FM_freq_to_freq_vars();
    load_committed_freq_to_temp();
}

void ui_state_proc(unsigned int state)
{
    uint8_t ev = ui_key_event;
    int f;
    if (ev != KEY_NONE) ui_key_event = KEY_NONE;

    switch (state) {
        case 0:
            if (ev != KEY_NONE) ui_enter_home_select(3, 1);
            break;

        case 1:     // 首页选中 乐曲
            if (ev == KEY_ENTER) {
                MusicModeEnter();
                ui_goto(400);
            } else if (ev == KEY_UP || ev == KEY_DOWN) {
                ui_select_item(0, 3, 4, 2);
            } else if (NOKEY_clock10s_flag) {
                ui_goto(0);
            }
            break;

        case 2:     // 首页选中 设置
            if (ev == KEY_ENTER) {
								// 新增：先同步红外修改的g_FM_freq到freq_*
								sync_g_FM_freq_to_freq_vars();
								// 再加载到临时变量，保证界面显示最新值
                load_committed_freq_to_temp();
                ui_goto(101);
            } else if (ev == KEY_UP || ev == KEY_DOWN) {
                ui_select_item(0, 4, 3, 1);
            } else if (NOKEY_clock10s_flag) {
                ui_goto(0);
            }
            break;

        case 101:
            if      (ev == KEY_UP)   ui_select_item(1, 1, 8, 108);
            else if (ev == KEY_DOWN) ui_select_item(1, 1, 2, 102);
            else if (ev == KEY_INC)  change_digit(&tempfreq_hundred, a1_s1,  1, 101);
            else if (ev == KEY_DEC)  change_digit(&tempfreq_hundred, a1_s1, -1, 101);
            break;

        case 102:
            if      (ev == KEY_UP)   ui_select_item(1, 2, 1, 101);
            else if (ev == KEY_DOWN) ui_select_item(1, 2, 3, 103);
            else if (ev == KEY_INC)  change_digit(&tempfreq_ten, a1_s2,  1, 102);
            else if (ev == KEY_DEC)  change_digit(&tempfreq_ten, a1_s2, -1, 102);
            break;

        case 103:
            if      (ev == KEY_UP)   ui_select_item(1, 3, 2, 102);
            else if (ev == KEY_DOWN) ui_select_item(1, 3, 5, 105);
            else if (ev == KEY_INC)  change_digit(&tempfreq_one, a1_s3,  1, 103);
            else if (ev == KEY_DEC)  change_digit(&tempfreq_one, a1_s3, -1, 103);
            break;

        case 105:
            if      (ev == KEY_UP)   ui_select_item(1, 5, 3, 103);
            else if (ev == KEY_DOWN) ui_select_item(1, 5, 7, 107);
            else if (ev == KEY_INC)  change_digit(&tempfreq_tenth, a1_s5,  1, 105);
            else if (ev == KEY_DEC)  change_digit(&tempfreq_tenth, a1_s5, -1, 105);
            break;

        case 107:
            if      (ev == KEY_UP)    ui_select_item(1, 7, 5, 105);
            else if (ev == KEY_DOWN)  ui_select_item(1, 7, 8, 108);
            else if (ev == KEY_ENTER) {
                load_committed_freq_to_temp();
                ui_goto(0);
            }
            break;

        case 108:
            if      (ev == KEY_UP)   ui_select_item(1, 8, 7, 107);
            else if (ev == KEY_DOWN) ui_select_item(1, 8, 1, 101);
            else if (ev == KEY_ENTER) {
                f = tempfreq_hundred*1000 + tempfreq_ten*100 + tempfreq_one*10 + tempfreq_tenth;
                if (f >= 880 && f <= 1080) {
                    freq_hundred=tempfreq_hundred;
                    freq_ten=tempfreq_ten;
                    freq_one=tempfreq_one;
                    freq_tenth=tempfreq_tenth;
                    g_FM_freq = (uint32_t)f;
                    make_fm_cmd(g_FM_freq);
                    UARTStringPut(UART4_BASE, g_FM_ATCmd);
                    ui_goto(300);
                } else {
                    ui_goto(200);
                }
            }
            break;

        case 200:
            if (NOKEY_clock5s_flag || NOKEY_clock10s_flag) ui_goto(101);
            break;

        case 300:
            if (NOKEY_clock5s_flag || NOKEY_clock10s_flag) ui_goto(0);
            break;

        case 400:   // 乐曲页：接收端本地静音/取消静音
            if      (ev == KEY_UP)   ui_select_item(4, 2, 3, 401);
            else if (ev == KEY_DOWN) ui_select_item(4, 2, 3, 401);
            else if (ev == KEY_ENTER || ev == KEY_INC || ev == KEY_DEC) {
                MusicMuteToggle();
                update_music_strings();
                ui_draw_item(4, 2);
            }
            break;

        case 401:   // 乐曲页：返回首页，停止接收端蜂鸣器复刻输出
            if      (ev == KEY_UP)   ui_select_item(4, 3, 2, 400);
            else if (ev == KEY_DOWN) ui_select_item(4, 3, 2, 400);
            else if (ev == KEY_ENTER) {
                MusicModeExit();
                ui_goto(0);
            }
            break;

        default:
            ui_goto(0);
            break;
    }
}

// 兼容旧exp5.c中的函数原型；新版SysTick不再调用这些函数。
void ENTER_detect(void) {}
void DOWN_detect(void) {}
void UP_detect(void) {}
void INCREASE_detect(void) {}
void DECREASE_detect(void) {}
