"""Gate before any keyboard input: the foreground window must belong to the copy. A Windows Firewall prompt that holds
the foreground is dismissed with its Cancel button (Cancel = block) and recorded; any other foreground
refuses the input. `focus` steps (the copy raising its own window) are allowed only when the run says so."""
FIREWALL_IMAGES = ('PickerHost.exe', 'FirewallNotificationDialogServer.exe')


def decide(fg, copy_pids, allow_focus=False, steps=()):
    """-> 'ok' | 'cancel_firewall' | 'focus' | 'refuse'. fg is winfg.py info output."""
    if fg.get('pid') in set(copy_pids): return 'ok'
    if fg.get('image', '').casefold() in {i.casefold() for i in FIREWALL_IMAGES}: return 'cancel_firewall'
    if allow_focus and steps and steps[0] == 'focus': return 'focus'
    return 'refuse'


class InputRefused(Exception):
    pass


def gate(host, copy_pids, steps, allow_focus, record, tries=3):
    """Returns once input may be sent; raises InputRefused otherwise. record(dict) logs each Cancel press."""
    for _ in range(tries):
        fg = host.foreground()
        verdict = decide(fg, copy_pids, allow_focus, steps)
        if verdict in ('ok', 'focus'): return verdict
        if verdict == 'refuse':
            raise InputRefused(f"foreground is {fg.get('image') or '?'} {fg.get('title', '')!r}, not the game copy")
        result = host.cancel_firewall(FIREWALL_IMAGES)
        record({'foreground': fg, 'result': result})
        if not result.get('cancelled'):
            raise InputRefused('firewall prompt holds the foreground and Cancel did not work: ' + str(result.get('how')))
        host.sleep(1.5)
    raise InputRefused('foreground still not the game copy after cancelling prompts')
