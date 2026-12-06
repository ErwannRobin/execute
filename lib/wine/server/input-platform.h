/* Each browser surface exposes one client area. Browser hit testing supplies
 * its HWND; Wine still resolves capture and foreground keyboard routing. */
int is_window_visible(user_handle_t hwnd)
{
    struct window *win=get_user_object(hwnd,NTUSER_OBJ_WINDOW);
    return is_visible(win) && !is_minimized(win);
}
#define shallow_window_from_point(desktop,x,y) 0
#define window_thread_from_point(hwnd,x,y) get_window_thread(hwnd)
#define get_hardware_input_desktop(win) get_thread_desktop(current,0)
#define set_input_desktop(station,desktop) ((desktop)==display_desktop)
#define set_clip_rectangle(...) ((void)0)
#define set_window_rect_visible(...) ((void)0)
#define is_cursor_clipped(...) 0
#define queue_cursor_message(...) ((void)0)
#define prepend_cursor_history(...) ((void)0)
#define send_hook_ll_message(...) 0
#define get_foreground_thread(...) NULL /* no raw-input subscriptions */
#define rawmouse_init(...) 0
#define rawkeyboard_init(...) ((void)0)
#define dispatch_rawinput_message(...) ((void)0)
#define queue_custom_hardware_message(...) set_error(STATUS_NOT_SUPPORTED)
#define key_repeat_timeout NULL /* browser keydown events include repeats */
static unsigned int last_input_time;
static struct hardware_msg_data hardware_reply;
#undef get_reply_max_size
#undef set_reply_data
#define get_reply_max_size() sizeof(hardware_reply)
#define set_reply_data(data,size) memcpy(&hardware_reply,data,size)
