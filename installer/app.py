#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Kordoff @ Cars Done
"""The installer's window, and the same without a window:

    python app.py                              the window
    python app.py check|install|logs|restart|uninstall [--host ADDRESS]      on the command line; it asks for the password
    python app.py install --no-wifi-adapter                                  without the files for USB Wi-Fi adapters

It installs the package that make_package.py made."""
import argparse
import getpass
import math
import os
import queue
import sys
import threading
import time
import webbrowser
from pathlib import Path

import finder
import headunit
from headunit import Problem

NAME = 'NBT Evo ID4 Installer'
HOST = finder.USUAL[0]                      # until the head unit is found, and if it is not
HERE = Path(getattr(sys, '_MEIPASS', Path(__file__).resolve().parent))      # _MEIPASS: inside the exe
PACKAGE = HERE / 'package' if hasattr(sys, '_MEIPASS') else HERE.parent / 'out' / 'installer' / 'package'
KEPT = []                                   # the window, to the very end: tkinter dies if another thread clears it away
LICENCES = HERE / 'licences' if hasattr(sys, '_MEIPASS') else HERE.parent
WEBSITE = 'https://cars-done.com'
CONTACT = (('WhatsApp', 'https://wa.me/359895653175', '#25d366'), ('Viber', 'viber://chat?number=%2B359895653175', '#7360f2'),
           ('Telegram', 'https://t.me/+359895653175', '#229ed9'))       # a chat with Cars Done

PARKED = ('The head unit restarts%s. The screen goes dark for about a minute, and there are no parking sensors and no reversing camera '
          'until it is back.\n\nIs the car parked, with the gear in P?')
UNTRIED = ('This head unit has the software %s. Nobody has tried this project on it yet: the menu entries may not appear, or Android Auto '
           'and Apple CarPlay may not start. You can uninstall again.\n\nInstall anyway?')
ROOM = ("The head unit's data disk is full. The trips that the navigation has recorded take %d MB of it (trails.sqlite and trips.sqlite).\n\n"
        "The installer can move them to the head unit's hard disk. It copies them, compares the copies and only then removes the originals. "
        'The map stays as it is. The navigation starts again with empty files, so it no longer knows the trips it recorded.\n\n'
        'This has worked in two cars so far. Afterwards the head unit restarts. When it is back, open SSH again if it is closed, and '
        'press Install once more.\n\nMove the files?')
OTHER = ('This PC has not been connected to this head unit before: its SSH key is new.\n\nThat is normal with another car, after a change of the head '
         'unit, or if SSH was opened anew on it. If none of this is so, something else may be answering at this address, and it would get the '
         'root password.\n\nGo on?')
NO_ANSWER = ('No answer at %s. The installer tried it through this network adapter of the PC:\n\n%s\n\nDoes the cable to the car go into this adapter? Then '
             'press No, and check the cable, the ignition and that SSH is open.\n\nPress Yes only if the laptop is connected to the car in another way, for '
             'example with a wireless ENET adapter. The root password then goes out over whatever network leads to this address, so first '
             'disconnect everything else, such as a VPN or another Wi-Fi.\n\nTry it in another way?')
CLOSE = 'The installer is still working. Close it anyway?'
CLOSE_INSTALL = ('The installation is not finished. If you close it now, do not restart the head unit: start the installer again and press '
                 'Install.\n\nClose it anyway?')
AGAIN = ('Last time you left out the files for USB Wi-Fi adapters.\n\nLeave them out again? With No they are installed, about 5 MB.')
WELCOME = '''Before you start:
  -  Park the car, gear in P, ignition on, with a battery charger if you have one.
  -  Connect the laptop to the car with an ENET cable.
  -  SSH has to be open on the head unit. This installer does not open it.

The installer looks for the head unit on the cable and fills in its IP address. You can also type it.

Then type the root password of the head unit and press Install.
'''
ABOUT = '''%s %s

Android Auto and Apple CarPlay for the BMW NBT Evo with iDrive 4. Free and open source, for noncommercial use.

Developed by Kordoff @ Cars Done. With open source work by nanaisu (NBT-AAD), Valentin Radu, JayJay3071 and other contributors of NBT \
Android Auto / CarPlay. The installer itself is under the GNU GPL version 3.

Without any warranty. Not affiliated with BMW, Apple or Google.

Open the folder with all licences?'''


def package_version():
    try:
        return headunit.load_package(PACKAGE)[0]
    except Problem:
        return ''


def can_open(link):
    """False: a link for an app that is not on this PC. Windows would then offer to look for one in its store."""
    scheme = link.split(':')[0]
    if sys.platform != 'win32' or scheme in ('http', 'https'):
        return True
    import winreg
    try:
        winreg.CloseKey(winreg.OpenKey(winreg.HKEY_CLASSES_ROOT, scheme + r'\shell\open\command'))
        return True
    except OSError:
        return False


def no_answer(host, own, index):
    """the question when nobody answered through an adapter that was only a guess"""
    return NO_ANSWER % (host, finder.adapter_name(index) or own)


def do(job, unit, report, target=None, package=None, accept=None, move=None, leave=lambda before: False):
    """Returns the last word for the window if that is not Done."""
    if job == 'check':
        headunit.check(unit, report)
    elif job == 'install':
        if not headunit.install(unit, report, package, accept, move, leave):
            try:
                headunit.restart(unit, report)
            except Problem as problem:
                raise Problem('The recorded trips are moved, but the head unit was not restarted. Restart it the way you normally do, then press '
                              'Install again.\n%s' % problem) from problem
            report.log('NOT installed yet. When the head unit is back, open SSH again if it is closed, then press Install once more.')
            return 'Not installed yet'
        try:
            headunit.restart(unit, report)
        except Problem as problem:
            raise Problem('It is installed, but the head unit was not restarted. Press Restart head unit, or restart it the way you normally '
                          'do.\n%s' % problem) from problem
        report.log('Then: Multimedia > Android Auto or Apple CarPlay.')
    elif job == 'logs':
        headunit.save_logs(unit, report, target)
    else:
        {'restart': headunit.restart, 'uninstall': headunit.uninstall}[job](unit, report)


def log_name():
    return 'nbt-evo-id4-logs-%s.zip' % time.strftime('%Y%m%d-%H%M%S')


# ----------------------------------------------------------------------------------------------------------------------------------
class Switch:
    """An on / off switch with a text: its knob slides to the right for on, to the left for off. The text is bold for on and grey for off.
    Mouse, or Tab and the space bar"""
    STEPS, MS = 10, 14

    def __init__(self, window, parent, text, variable):
        tk, px = window.tk, window.px
        self.window, self.variable, self.on, self.waits = window, variable, True, None
        self.place = self.STEPS * variable.get()        # 0: off, STEPS: on, between: on its way
        self.pictures = [self.picture(step / self.STEPS, window.BLUE) for step in range(self.STEPS + 1)]
        self.pale = [self.picture(step, window.BLUE, 0.4) for step in (0, 1)]       # while a job runs
        self.frame = tk.Frame(parent, bg=window.PAGE, highlightthickness=px(1), highlightbackground=window.PAGE, highlightcolor=window.BLUE,
                              takefocus=1, padx=px(3), pady=px(3), cursor='hand2')
        self.knob = tk.Label(self.frame, bg=window.PAGE, bd=0)
        self.word = tk.Label(self.frame, bg=window.PAGE, font=window.font(13, 'bold'), width=3, anchor='w')
        self.text = tk.Label(self.frame, bg=window.PAGE, text=text, anchor='w')
        self.knob.pack(side='left')
        self.word.pack(side='left', padx=(px(8), px(4)))
        self.text.pack(side='left')
        for part in (self.frame, self.knob, self.word, self.text):
            part.bind('<Button-1>', lambda _: self.invoke())
        self.frame.bind('<space>', lambda _: self.invoke())
        self.paint()

    def picture(self, way, blue, strength=1.0):
        """The switch with its knob at way (0 left, 1 right), with soft edges, which a canvas does not draw."""
        px, page = self.window.px, self.window.PAGE
        width, height = px(42), px(24)
        rgb = lambda colour: [int(colour[place:place + 2], 16) for place in (1, 3, 5)]
        mix = lambda one, two, part: [a + (b - a) * part for a, b in zip(one, two)]
        middle, knob = height / 2, height / 2 - px(3)
        back, white = rgb(page), rgb('#ffffff')
        track = mix(back, mix(rgb('#aab2bf'), rgb(blue), way), strength)
        centre = middle + way * (width - height)
        inside = lambda distance: min(1.0, max(0.0, distance + 0.5))        # how much of a pixel is within the edge
        rows = []
        for y in range(height):
            row = []
            for x in range(width):
                across, down = x + 0.5, y + 0.5 - middle
                near = min(max(across, middle), width - middle)
                colour = mix(back, track, inside(middle - math.hypot(across - near, down)))
                colour = mix(colour, white, inside(knob - math.hypot(across - centre, down)))
                row.append('#%02x%02x%02x' % tuple(round(part) for part in colour))
            rows.append('{%s}' % ' '.join(row))
        image = self.window.tk.PhotoImage(master=self.window.root, width=width, height=height)
        image.put(' '.join(rows))
        return image

    def pack(self, **options):
        self.frame.pack(**options)

    def invoke(self):
        if self.on:
            self.variable.set(not self.variable.get())
            self.slide()

    def slide(self):
        if self.waits:
            self.frame.after_cancel(self.waits)
        goal = self.STEPS * self.variable.get()
        self.place += (goal > self.place) - (goal < self.place)
        self.waits = self.frame.after(self.MS, self.slide) if self.place != goal else None
        self.paint()

    def configure(self, state):
        self.on = state == 'normal'
        self.frame.configure(cursor='hand2' if self.on else 'arrow', takefocus=int(self.on))
        self.paint()

    def paint(self):
        window, chosen = self.window, self.variable.get()
        self.knob.configure(image=self.pictures[self.place] if self.on else self.pale[chosen])
        self.word.configure(text='On' if chosen else 'Off', fg='#a4abb7' if not self.on else window.BLUE if chosen else window.SOFT)
        self.text.configure(fg=window.INK if self.on and chosen else '#a4abb7', font=window.font(13, 'bold' if chosen else 'normal'))


class Window(headunit.Report):
    HEAD, PAGE, CARD, INK, SOFT = '#14171c', '#f3f5f8', '#ffffff', '#1b1f26', '#667080'
    BLUE, LINE, RED = '#1668dc', '#d8dde5', '#c0362c'

    def __init__(self):
        import tkinter as tk
        from tkinter import filedialog, messagebox, ttk
        self.tk, self.ttk, self.boxes, self.files = tk, ttk, messagebox, filedialog
        if sys.platform == 'win32':
            import ctypes
            try:
                ctypes.windll.shcore.SetProcessDpiAwareness(1)      # sharp text on scaled screens
            except (AttributeError, OSError):
                pass
        self.root = root = tk.Tk()
        root.withdraw()
        self.scale = max(1.0, root.winfo_fpixels('1i') / 96)
        self.version = package_version()
        self.inbox = queue.Queue()          # the worker never touches the window: it puts functions in here
        self.busy = ''                      # the job that runs
        self.halt = threading.Event()       # set: the search for the head unit that has it stops
        self.known = False                  # a head unit was found
        self.ways = {}                      # head unit's address: this PC's on that cable
        self.filled = HOST                  # the address that we put in, not the person
        self.build()
        root.protocol('WM_DELETE_WINDOW', self.close)
        width = min(self.px(820), root.winfo_screenwidth() - 40)
        height = min(self.px(720), root.winfo_screenheight() - 90)
        root.geometry('%dx%d+%d+%d' % (width, height, (root.winfo_screenwidth() - width) // 2,
                                       max(0, (root.winfo_screenheight() - height) // 2 - 20)))
        root.minsize(min(self.px(720), width), min(self.px(560), height))
        root.deiconify()
        self.look()
        self.search()

    def px(self, size):
        return round(size * self.scale)

    def font(self, size, weight='normal', family='Segoe UI'):
        return (family, -self.px(size), weight)

    def build(self):
        tk, px = self.tk, self.px
        root = self.root
        root.title(NAME)
        root.configure(bg=self.PAGE)
        if sys.platform == 'win32':
            root.iconbitmap(str(HERE / 'assets' / 'installer.ico'))

        head = tk.Frame(root, bg=self.HEAD, padx=px(28), pady=px(18))
        head.pack(fill='x')
        size = min((200, 250, 300, 400), key=lambda width: abs(width - px(200)))
        self.logo = tk.PhotoImage(file=str(HERE / 'assets' / ('cars-done-%d.png' % size)))
        logo = tk.Label(head, image=self.logo, bg=self.HEAD, bd=0, cursor='hand2')
        logo.pack(side='left')
        logo.bind('<Button-1>', lambda _: webbrowser.open(WEBSITE))
        title = tk.Frame(head, bg=self.HEAD)
        title.pack(side='left', padx=(px(28), 0))
        tk.Label(title, text='NBT Evo ID4', bg=self.HEAD, fg='white', font=self.font(26, 'bold')).pack(anchor='w')
        tk.Label(title, text='Android Auto and Apple CarPlay for iDrive 4', bg=self.HEAD, fg='#c3cad6', font=self.font(14)).pack(anchor='w')
        tk.Label(title, text='Version ' + self.version if self.version else 'No package: run make_package.py first', bg=self.HEAD,
                 fg='#8d97a8', font=self.font(12)).pack(anchor='w', pady=(px(4), 0))

        foot = tk.Frame(root, bg=self.PAGE, padx=px(28))
        foot.pack(side='bottom', fill='x', pady=(0, px(12)))
        self.link(foot, 'About and licences', self.about).pack(side='right')
        self.link(foot, 'cars-done.com', lambda: webbrowser.open(WEBSITE)).pack(side='left')
        tk.Label(foot, text='Questions? Write to us:', bg=self.PAGE, fg=self.SOFT, font=self.font(12)).pack(side='left', padx=(px(24), px(4)))
        self.contacts = {}
        for name, link, colour in CONTACT:
            self.contacts[name] = tk.Button(foot, text=name, command=lambda name=name, link=link: self.contact(name, link), bg=colour, fg='white',
                                            activebackground=colour, activeforeground='white', relief='flat', bd=0, padx=px(10), pady=px(3),
                                            font=self.font(12, 'bold'), cursor='hand2')
            self.contacts[name].pack(side='left', padx=(px(6), 0))

        page = tk.Frame(root, bg=self.PAGE, padx=px(28), pady=px(18))
        page.pack(fill='both', expand=True)
        entries = tk.Frame(page, bg=self.PAGE)
        entries.pack(fill='x')
        self.host = self.entry(entries, 'IP address of the head unit', 0)
        self.host.insert(0, HOST)
        self.hint = tk.Label(entries, bg=self.PAGE, fg=self.SOFT, font=self.font(12), anchor='w')
        self.hint.grid(row=2, column=0, columnspan=2, sticky='ew', pady=(px(4), 0))
        self.password = self.entry(entries, 'Root password', 1, show='\u2022')
        self.password.bind('<Return>', lambda _: self.start('install'))
        self.password.focus_set()

        row = tk.Frame(page, bg=self.PAGE)
        row.pack(fill='x', pady=(px(16), px(16)))
        self.buttons = [self.button(row, 'Install / Update', 'install', self.BLUE, 'white', '#0f56b8')]
        self.buttons[0].pack(side='left')
        for text, job, colour in (('Uninstall', 'uninstall', self.RED), ('Restart head unit', 'restart', self.INK), ('Save logs', 'logs', self.INK)):
            button = self.button(row, text, job, self.CARD, colour, '#e8ecf2')
            button.pack(side='right', padx=(px(8), 0))
            self.buttons.append(button)

        self.adapters = tk.BooleanVar(root, True)
        self.switch = Switch(self, page, 'Install the files for USB Wi-Fi adapters (about 5 MB)', self.adapters)
        self.switch.pack(anchor='w', pady=(0, px(12)))

        self.status = tk.Label(page, text='Ready', bg=self.PAGE, fg=self.INK, font=self.font(13), anchor='w')
        self.status.pack(fill='x')
        self.bar = tk.Canvas(page, height=px(6), bg=self.LINE, highlightthickness=0)
        self.bar.pack(fill='x', pady=(px(6), px(16)))
        self.part = self.bar.create_rectangle(0, 0, 0, 0, fill=self.BLUE, width=0)
        self.fraction = 0                   # None: a piece that moves to and fro

        box = tk.Frame(page, bg=self.CARD, highlightbackground=self.LINE, highlightthickness=1)
        box.pack(fill='both', expand=True)
        scroll = self.ttk.Scrollbar(box)
        scroll.pack(side='right', fill='y')
        self.text = tk.Text(box, height=6, bg=self.CARD, fg=self.INK, bd=0, padx=px(14), pady=px(10), wrap='word', font=self.font(13),
                            spacing1=px(2), yscrollcommand=scroll.set, state='disabled', cursor='arrow')
        self.text.pack(side='left', fill='both', expand=True)
        self.text.tag_configure('bad', foreground=self.RED)
        self.text.tag_configure('good', foreground='#1a7f45')
        scroll.configure(command=self.text.yview)
        self.write(WELCOME)
        if not self.version:
            self.buttons[0].configure(state='disabled', bg=self.LINE)

    def entry(self, parent, label, column, **options):
        tk, px = self.tk, self.px
        parent.columnconfigure(column, weight=1, uniform='entries')
        gap = (0, px(8)) if column == 0 else (px(8), 0)
        tk.Label(parent, text=label, bg=self.PAGE, fg=self.SOFT, font=self.font(12)).grid(row=0, column=column, sticky='w', padx=gap)
        frame = tk.Frame(parent, bg=self.CARD, highlightbackground=self.LINE, highlightcolor=self.BLUE, highlightthickness=1)
        frame.grid(row=1, column=column, sticky='ew', padx=gap, pady=(px(3), 0))
        entry = tk.Entry(frame, bd=0, bg=self.CARD, fg=self.INK, font=self.font(15), disabledbackground=self.PAGE, **options)
        entry.pack(fill='x', padx=px(10), pady=px(8))
        return entry

    def button(self, parent, text, job, back, ink, hover):
        button = self.tk.Button(parent, text=text, command=lambda: self.start(job), bg=back, fg=ink, activebackground=hover, activeforeground=ink,
                                disabledforeground='#a4abb7', relief='flat', bd=0, padx=self.px(18), pady=self.px(9),
                                font=self.font(14, 'bold' if job == 'install' else 'normal'), cursor='hand2')
        button.bind('<Enter>', lambda _: button['state'] == 'normal' and button.configure(bg=hover))
        button.bind('<Leave>', lambda _: button['state'] == 'normal' and button.configure(bg=back))
        return button

    def link(self, parent, text, command):
        label = self.tk.Label(parent, text=text, bg=self.PAGE, fg=self.BLUE, font=self.font(12), cursor='hand2')
        label.bind('<Button-1>', lambda _: command())
        return label

    # what the worker calls
    def log(self, text):
        self.inbox.put(lambda: self.write(text))

    def progress(self, fraction, text):
        self.inbox.put(lambda: self.show(fraction, text))

    def ask(self, title, text, icon='warning', default='no'):
        """a yes / no question from the worker, which waits for the answer"""
        answer = queue.Queue()
        self.inbox.put(lambda: answer.put(self.boxes.askyesno(title, text, icon=icon, default=default, parent=self.root)))
        return answer.get()

    # what only the window's own thread calls
    def look(self):
        try:
            while True:
                self.inbox.get_nowait()()
        except queue.Empty:
            pass
        self.paint()
        self.root.after(30, self.look)

    def write(self, text, tag=''):
        self.text.configure(state='normal')
        self.text.insert('end', text + '\n', tag)
        self.text.configure(state='disabled')
        self.text.see('end')

    def show(self, fraction, text):
        self.status.configure(text=text)
        self.fraction = fraction

    def paint(self):
        width, height = self.bar.winfo_width(), self.bar.winfo_height()
        if self.fraction is None:
            place = abs(time.monotonic() % 3 / 1.5 - 1) * 0.75
            self.bar.coords(self.part, place * width, 0, (place + 0.25) * width, height)
        else:
            self.bar.coords(self.part, 0, 0, self.fraction * width, height)

    # the search for the head unit's address
    def search(self):
        self.halt.set()
        self.halt = halt = threading.Event()
        self.hint.configure(text='Looking for the head unit', fg=self.SOFT)
        threading.Thread(target=self.seek, args=(halt,), daemon=True).start()

    def seek(self, halt):
        """goes on until a head unit is found: the cable may come later, and Windows needs half a minute for its address on it.
        A quick look every few seconds; if that finds nothing, all addresses, and those again after a minute's rest"""
        def tell(text, address=''):
            self.inbox.put(lambda: halt.is_set() or self.found(text, address))

        def part(fraction):
            tell('Searching all addresses on the cable: %d %%' % (fraction * 100))

        looks, rested = 0, time.monotonic()
        try:
            while not halt.is_set():
                cables = finder.cables()
                looks = looks + 1 if cables else 0
                if not cables:
                    tell('No car on the cable yet. Is it plugged in, and the ignition on?')
                every = looks > 1 and time.monotonic() >= rested
                for cable in cables:
                    found = finder.near(cable, halt.is_set)
                    if every and not finder.head_units(found):
                        found += finder.everywhere(cable, halt.is_set, part)
                        rested = time.monotonic() + 60
                    address, text = finder.choose(found)
                    if address:
                        self.ways[address] = cable[0]
                        tell(text, address)
                        return
                    tell(text or 'No head unit found on the cable yet. Is SSH open on it?')
                halt.wait(3)
        except Exception as error:          # the address can still be typed
            tell('The search does not work on this PC (%s). Please type the address' % type(error).__name__)

    def found(self, text, address):
        self.known = bool(address)
        if address and self.host.get().strip() not in ('', self.filled, address):
            text, address = text + ', but you typed another address', ''
        if address:
            self.host.delete(0, 'end')
            self.host.insert(0, address)
            self.filled = address
        self.hint.configure(text=text, fg='#1a7f45' if address else self.SOFT)

    def start(self, job):
        if self.busy or (job == 'install' and not self.version):
            return
        host, password, target = self.host.get().strip(), self.password.get(), None
        if not host or not password:
            self.boxes.showinfo(NAME, 'Please type the IP address and the root password of the head unit.', parent=self.root)
            return
        if job in ('install', 'restart'):
            when = ' at the end' if job == 'install' else ''
            if not self.boxes.askyesno('Is the car parked?', PARKED % when, icon='warning', default='no', parent=self.root):
                return
        elif job == 'uninstall':
            if not self.boxes.askyesno(NAME, 'Remove Android Auto and Apple CarPlay from the head unit?', icon='warning', default='no',
                                       parent=self.root):
                return
        elif job == 'logs':
            target = self.files.asksaveasfilename(parent=self.root, initialfile=log_name(), defaultextension='.zip',
                                                  filetypes=[('Zip file', '*.zip')])
            if not target:
                return
        self.busy = job
        self.halt.set()
        if not self.known:
            self.hint.configure(text='')
        for button in (*self.buttons, self.switch):
            button.configure(state='disabled')
        self.buttons[0].configure(bg=self.LINE)
        self.text.configure(state='normal')
        self.text.delete('1.0', 'end')
        self.text.configure(state='disabled')
        self.show(None, 'Connecting')
        threading.Thread(target=self.work, args=(job, host, password, target, not self.adapters.get()), daemon=True).start()

    def work(self, job, host, password, target, leave):
        try:
            package = headunit.load_package(PACKAGE) if job == 'install' else None
            own, index = self.ways.get(host, ''), None
            if not own:
                own, index = finder.way(host)
            elif own not in [address for address, _ in finder.cables()]:
                self.known = False          # the cable is out or has a new address: this try fails, and then the search starts again
            with headunit.HeadUnit(host, password, own=own, trust=lambda: self.ask('Another head unit', OTHER),
                                   other_way=lambda: index is not None and self.ask('No answer', no_answer(host, own, index))) as unit:
                last = do(job, unit, self, target, package, lambda version: self.ask('New software version', UNTRIED % version),
                          lambda size: self.ask('The disk is full', ROOM % size),
                          lambda before: leave or before and self.ask('USB Wi-Fi adapters', AGAIN, 'question', 'yes'))
            self.inbox.put(lambda: self.finish(True, last or 'Done'))
        except Problem as problem:
            text = str(problem)
            self.inbox.put(lambda: self.finish(False, text))
        except Exception as error:          # a fault of this program: say so instead of standing still
            text = 'Unexpected fault: %s: %s' % (type(error).__name__, error)
            self.inbox.put(lambda: self.finish(False, text))

    def finish(self, good, text):
        self.busy = ''
        self.show(1 if good else 0, text if good else 'Stopped')
        self.write(text, 'good' if text == 'Done' else 'bad')
        for button in (*self.buttons[0 if self.version else 1:], self.switch):
            button.configure(state='normal')
        self.buttons[0].configure(bg=self.BLUE if self.version else self.LINE)
        if not good and not self.known:
            self.search()

    def contact(self, name, link):
        if not can_open(link):
            self.boxes.showinfo(NAME, '%s is not on this PC. Please try one of the others.' % name, parent=self.root)
        elif sys.platform == 'win32':
            os.startfile(link)
        else:
            webbrowser.open(link)

    def about(self):
        if self.boxes.askyesno('About', ABOUT % (NAME, self.version), icon='info', default='no', parent=self.root):
            os.startfile(LICENCES) if sys.platform == 'win32' else webbrowser.open(LICENCES.as_uri())

    def close(self):
        if self.busy and not self.boxes.askyesno(NAME, CLOSE_INSTALL if self.busy == 'install' else CLOSE, icon='warning', default='no',
                                                 parent=self.root):
            return
        self.halt.set()
        self.root.destroy()


# ----------------------------------------------------------------------------------------------------------------------------------
def find():
    """(the head unit's address, this PC's on that cable) for the command line: a quick look on the cable, else the usual one and ''"""
    for cable in finder.cables():
        address, text = finder.choose(finder.near(cable))
        if text:
            print(text)
        if address:
            return address, cable[0]
    return HOST, ''


def command_line(options):
    def yes(text):
        return options.yes or sure(text)

    def sure(text):                         # --yes does not answer these
        return input(text + ' [y/N] ').strip().lower() in ('y', 'yes')

    package = headunit.load_package(PACKAGE) if options.job == 'install' else None
    if options.job in ('install', 'restart') and not yes(PARKED % (' at the end' if options.job == 'install' else '')):
        return
    host, own = (options.host, '') if options.host else find()
    index = None
    if not own:
        own, index = finder.way(host)
    password = getpass.getpass('Root password of %s: ' % host)
    with headunit.HeadUnit(host, password, options.port, own=own, trust=lambda: sure(OTHER),
                           other_way=lambda: index is not None and sure(no_answer(host, own, index))) as unit:
        do(options.job, unit, headunit.Report(), log_name(), package, lambda version: yes(UNTRIED % version),
           lambda size: sure(ROOM % size),
           lambda before: options.no_wifi_adapter or before and yes(AGAIN))


def main():
    parser = argparse.ArgumentParser(description=NAME)
    parser.add_argument('job', nargs='?', choices=['check', 'install', 'logs', 'restart', 'uninstall'], help='nothing: open the window')
    parser.add_argument('--host', help='nothing: look for it on the cable, else %s' % HOST)
    parser.add_argument('--port', type=int, default=22)
    parser.add_argument('--yes', action='store_true', help='the car is parked, and an untried software version is fine')
    parser.add_argument('--no-wifi-adapter', action='store_true', help='install: leave out the files for USB Wi-Fi adapters')
    options = parser.parse_args()
    if not options.job:
        KEPT.append(Window())
        KEPT[0].root.mainloop()
        return
    try:
        command_line(options)
    except Problem as problem:
        sys.exit(str(problem))


if __name__ == '__main__':
    main()
