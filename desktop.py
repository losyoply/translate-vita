"""Vita Translate Desktop beta: macOS / Windows, AI image mode."""
import sys
import os
from pathlib import Path
import tempfile
import socket
_test_directory=None
MANAGED=False
if '--self-test' in sys.argv or '--ui-smoke-test' in sys.argv:
    _test_directory=tempfile.TemporaryDirectory(prefix='vita-desktop-smoke-')
    os.environ['VITATRANSLATE_DATA']=_test_directory.name
    with socket.socket() as a,socket.socket() as b:
        a.bind(('127.0.0.1',0));b.bind(('127.0.0.1',0))
        os.environ['VITATRANSLATE_API_PORT']=str(a.getsockname()[1])
        os.environ['VITATRANSLATE_GATEWAY_PORT']=str(b.getsockname()[1])
elif sys.platform=='darwin' and not any(arg in sys.argv for arg in ('--worker-api','--worker-gateway')):
    existing=Path.home()/'PSV-Dev-Service'
    agents=Path.home()/'Library/LaunchAgents'
    MANAGED=(existing/'.private'/'translation.json').is_file() and all((agents/(name+'.plist')).is_file() for name in ('local.psv.translation','local.psv.tls-gateway'))
    if MANAGED:
        os.environ['VITATRANSLATE_DATA']=str(existing)
import desktop_core as core
import offline_index

def worker():
    core.initialize()
    # Windowed Windows executables have no Python stdout/stderr.
    for name in ('stdout','stderr'):
        if getattr(sys,name) is None:
            setattr(sys,name,core.BoundedLogStream(core.DATA/'logs'/('worker-'+('api' if '--worker-api' in sys.argv else 'gateway')+'.log')))
    if '--worker-api' in sys.argv:
        import server
        import uvicorn
        uvicorn.run(server.app,host='127.0.0.1',port=core.API_PORT,log_config=None,access_log=False)
    else:
        import remote_gateway
        remote_gateway.main()

def open_folder(path):
    import subprocess
    if os.name=='nt':os.startfile(str(path))
    elif sys.platform=='darwin':subprocess.Popen(['open',str(path)])
    else:subprocess.Popen(['xdg-open',str(path)])

def main():
    import tkinter as tk
    from tkinter import ttk,messagebox,filedialog
    import queue
    import threading
    import webbrowser
    core.initialize()
    services=core.BackgroundServices() if MANAGED else core.Services()
    root=tk.Tk()
    if '--ui-smoke-test' in sys.argv:root.withdraw()
    unified=(core.RESOURCE/'desktop-assets'/'psv_translate_capture_v11.suprx').is_file()
    index_helper=offline_index.helper_path(core.RESOURCE)
    index_supported=unified and index_helper.is_file()
    release_version='1.0 Pre4' if index_supported else '1.0 Pre3' if unified else '0.9.7 Alpha.3'
    root.title('Vita Translate Desktop · '+release_version)
    root.geometry('1080x750')
    root.minsize(960,690)
    C={'bg':'#f4f6fa','paper':'#ffffff','ink':'#182436','muted':'#61718a','line':'#dce3ee','nav':'#162337','navtext':'#b9c7db','navactive':'#304664','accent':'#4169df','hover':'#3256c5','soft':'#e8edfc','green':'#167c62'}
    root.configure(bg=C['bg'])
    style=ttk.Style(root)
    if 'clam' in style.theme_names():style.theme_use('clam')
    font=('TkDefaultFont',13)
    style.configure('.',font=font,background=C['paper'],foreground=C['ink'])
    style.configure('TFrame',background=C['paper'])
    style.configure('TLabel',background=C['paper'],foreground=C['ink'],padding=0)
    style.configure('Muted.TLabel',foreground=C['muted'],font=('TkDefaultFont',11))
    style.configure('Sub.TLabel',font=('TkDefaultFont',15,'bold'))
    style.configure('TButton',font=('TkDefaultFont',12),padding=(13,9),background=C['paper'],foreground=C['ink'],bordercolor=C['line'],lightcolor=C['paper'],darkcolor=C['paper'],relief='flat')
    style.map('TButton',background=[('active',C['soft']),('disabled',C['bg'])],foreground=[('disabled',C['muted'])])
    style.configure('Primary.TButton',background=C['accent'],foreground='white',bordercolor=C['accent'],lightcolor=C['accent'],darkcolor=C['accent'])
    style.map('Primary.TButton',background=[('active',C['hover']),('disabled',C['line'])],foreground=[('disabled',C['muted']),('!disabled','white')])
    style.configure('TEntry',padding=9,fieldbackground=C['bg'],foreground=C['ink'],bordercolor=C['line'],insertcolor=C['ink'])
    style.configure('TCombobox',padding=7,fieldbackground=C['bg'],foreground=C['ink'],bordercolor=C['line'])
    style.configure('TRadiobutton',padding=5,background=C['paper'],foreground=C['ink'])
    style.configure('Treeview',rowheight=36,fieldbackground=C['paper'],background=C['paper'],foreground=C['ink'],bordercolor=C['line'])
    style.configure('Treeview.Heading',font=('TkDefaultFont',11,'bold'),padding=(5,8),background=C['bg'],foreground=C['muted'],relief='flat')
    style.map('Treeview',background=[('selected',C['soft'])],foreground=[('selected',C['ink'])])
    sidebar=tk.Frame(root,bg=C['nav'],width=204);sidebar.pack(side='left',fill='y');sidebar.pack_propagate(False)
    brand=tk.Frame(sidebar,bg=C['nav']);brand.pack(fill='x',padx=20,pady=(28,30))
    tk.Label(brand,text='VT',font=('TkDefaultFont',20,'bold'),bg=C['accent'],fg='white',padx=12,pady=7).pack(anchor='w')
    tk.Label(brand,text='Vita Translate',font=('TkDefaultFont',17,'bold'),bg=C['nav'],fg='white').pack(anchor='w',pady=(11,3))
    tk.Label(sidebar,text='工作台',font=('TkDefaultFont',11,'bold'),bg=C['nav'],fg=C['navtext']).pack(anchor='w',padx=22,pady=(0,8))
    nav=tk.Frame(sidebar,bg=C['nav']);nav.pack(fill='x',padx=12)
    tk.Label(sidebar,text='DESKTOP · PREVIEW' if unified else 'DESKTOP · ALPHA',font=('TkDefaultFont',10,'bold'),bg=C['nav'],fg=C['navtext']).pack(side='bottom',anchor='w',padx=22,pady=24)
    frame=tk.Frame(root,bg=C['bg']);frame.pack(side='left',fill='both',expand=True,padx=28,pady=24)
    heading=tk.StringVar();subheading=tk.StringVar()
    tk.Label(frame,textvariable=heading,font=('TkDefaultFont',25,'bold'),bg=C['bg'],fg=C['ink']).pack(anchor='w')
    tk.Label(frame,textvariable=subheading,font=('TkDefaultFont',12),bg=C['bg'],fg=C['muted']).pack(anchor='w',pady=(4,18))
    status=tk.StringVar(value='正式服務設定已連結；關閉 App 不會停止翻譯' if MANAGED else '請先完成 API 與連線設定')
    footer=tk.Frame(frame,bg=C['bg']);footer.pack(side='bottom',fill='x',pady=(12,0))
    tk.Label(footer,textvariable=status,font=('TkDefaultFont',11),bg=C['bg'],fg=C['muted'],wraplength=770,justify='left').pack(side='left')
    tk.Label(footer,text='v'+release_version,font=('TkDefaultFont',10),bg=C['bg'],fg=C['muted']).pack(side='right')
    pages=tk.Frame(frame,bg=C['line'],padx=1,pady=1);pages.pack(fill='both',expand=True)
    pages.grid_rowconfigure(0,weight=1);pages.grid_columnconfigure(0,weight=1)
    home,net,keys,install,prompt_tab,help_tab,advanced_tab,index_tab=[ttk.Frame(pages,padding=22) for _ in range(8)]
    nav_buttons={}
    def navigate(page,title,subtitle):
        page.tkraise();heading.set(title);subheading.set(subtitle)
        for p,b in nav_buttons.items():b.configure(bg=C['navactive'] if p==page else C['nav'],fg='white' if p==page else C['navtext'])
    entries=[(home,'總覽','翻譯工作台','選擇翻譯方式' if unified else '管理翻譯服務'),(install,'PSV 安裝','PSV 安裝','取得安裝檔並啟用遊戲'),(keys,'API 金鑰','API 金鑰','管理 Groq 或自訂 API'),(net,'連線設定','連線設定','選擇區域網路或遠端連線'),(prompt_tab,'翻譯偏好','翻譯偏好','自訂傳送給ai的提示詞'),(help_tab,'使用說明','使用說明','快速入門與疑難排解'),(advanced_tab,'進階設定','進階設定','字型預覽與資料夾')]
    if index_supported:entries.insert(2,(index_tab,'離線索引','離線索引','在電腦上建立 PSV 可用的翻譯包索引'))
    def go(page):
        entry=next(e for e in entries if e[0]==page)
        navigate(page,entry[2],entry[3])
    for page,name,title,subtitle in entries:
        if page in (keys,help_tab):
            tk.Label(nav,text='AI 翻譯' if page==keys else '其他',font=('TkDefaultFont',10,'bold'),bg=C['nav'],fg=C['navtext'],anchor='w',padx=12).pack(fill='x',pady=(13,3))
        page.grid(row=0,column=0,sticky='nsew')
        b=tk.Label(nav,text='  '+name,anchor='w',font=('TkDefaultFont',13,'bold'),bg=C['nav'],fg=C['navtext'],relief='flat',bd=0,highlightthickness=0,padx=12,pady=7 if index_supported else 9,cursor='hand2',takefocus=True)
        action=lambda event,p=page,t=title,s=subtitle:navigate(p,t,s)
        for event in ('<Button-1>','<Return>','<space>'):b.bind(event,action)
        b.pack(fill='x',pady=3);nav_buttons[page]=b
    navigate(home,entries[0][2],entries[0][3])
    jobs=queue.Queue();busy=False;closing=False
    buttons=[];protected_buttons=[]
    def btn(parent,text,fn,**kw):
        b=ttk.Button(parent,text=text,command=fn,**kw);buttons.append(b);return b
    def line(parent,text):
        ttk.Label(parent,text=text,style='Muted.TLabel',wraplength=730,justify='left').pack(anchor='w',pady=(5,9))
    def error(e):
        if isinstance(e,ValueError):return str(e)
        return '操作失敗：'+type(e).__name__+'。詳細狀態請查看資料夾中的日誌。'
    def task(label,fn,done=None):
        nonlocal busy
        if busy:return
        busy=True
        status.set(label+'…')
        for b in buttons:b.state(['disabled'])
        def run():
            try:jobs.put((True,fn(),done))
            except Exception as e:jobs.put((False,error(e),None))
        threading.Thread(target=run,daemon=True).start()
    def tick():
        nonlocal busy
        try:
            ok,value,done=jobs.get_nowait()
            busy=False
            for b in buttons:b.state(['disabled'] if b in protected_buttons else ['!disabled'])
            if ok:
                status.set('完成')
                if done:done(value)
            else:
                status.set(value);messagebox.showerror('操作失敗',value,parent=root)
        except queue.Empty:pass
        if not closing:root.after(100,tick)
    def open_url(url):webbrowser.open(url)
    def confirm_stop():
        if services.running():
            if not messagebox.askyesno('停止服務','變更連線設定前需要停止現有服務。繼續？',parent=root):return False
            services.stop()
        return True
    # Home: offline is independent of the desktop AI service.
    if unified:
        line(home,'選擇你想使用的翻譯方式，兩種方式可以同時使用。')
        offline_card=ttk.Frame(home);offline_card.pack(fill='x',pady=(0,4))
        ttk.Label(offline_card,text='本機離線翻譯',style='Sub.TLabel').pack(anchor='w')
        line(offline_card,'使用預先翻譯好的遊戲文本，自動顯示字幕。')
        offline_features=ttk.Frame(offline_card);offline_features.pack(fill='x',pady=(0,2))
        for i,feature in enumerate(('不需要網路','不需要 API Key','電腦可以關機','支援自動翻譯')):
            ttk.Label(offline_features,text='✓  '+feature,foreground=C['green']).grid(row=i//2,column=i%2,sticky='w',padx=(0,28),pady=0)
        offline_row=ttk.Frame(offline_card);offline_row.pack(fill='x',pady=4)
        offline_button=btn(offline_row,'取得 PSV 安裝檔（VPK）',lambda:go(install),style='Primary.TButton');offline_button.pack(side='left')
        btn(offline_row,'離線使用說明',lambda:go(install)).pack(side='left',padx=8)
        if index_supported:
            index_home_button=btn(offline_row,'建立索引',lambda:go(index_tab));index_home_button.pack(side='left')
        ttk.Label(offline_card,text='需要相容的 Hook 規則及遊戲翻譯包。',style='Muted.TLabel').pack(anchor='w',pady=(3,0))
        ttk.Separator(home,orient='horizontal').pack(fill='x',pady=(2,7))
    service_row=ttk.Frame(home);service_row.pack(fill='x')
    ttk.Label(service_row,text='AI 即時翻譯' if unified else '翻譯服務',style='Sub.TLabel').pack(side='left')
    service_label=tk.StringVar(value='未啟動')
    service_badge=tk.Label(service_row,textvariable=service_label,font=('TkDefaultFont',11,'bold'),bg=C['bg'],fg=C['muted'],padx=10,pady=6)
    service_badge.pack(side='right')
    if unified:
        line(home,'截取遊戲畫面，使用 AI 即時翻譯，不必事先準備翻譯包。')
        ai_status=tk.StringVar(value='API 尚未設定　｜　連線尚未設定')
        ttk.Label(home,textvariable=ai_status,style='Muted.TLabel').pack(anchor='w',pady=(0,6))
        ai_setup_row=ttk.Frame(home);ai_setup_row.pack(fill='x',pady=(0,3))
        def ai_next():
            if not core.api_configured():go(keys)
            elif not saved_cfg.get('mode'):go(net)
            else:go(install)
        ai_setup_button=btn(ai_setup_row,'開始設定 AI 翻譯',ai_next,style='Primary.TButton');ai_setup_button.pack(side='left')
        btn(ai_setup_row,'API 設定',lambda:go(keys)).pack(side='left',padx=6)
        btn(ai_setup_row,'連線設定',lambda:go(net)).pack(side='left')
    bar=ttk.Frame(home);bar.pack(fill='x',pady=4 if unified else 8)
    start_button=btn(bar,'啟動翻譯服務',lambda:task('啟動服務',services.start),style='Primary.TButton');start_button.pack(side='left',padx=(0,6))
    stop_button=btn(bar,'停止服務',lambda:task('停止服務',services.stop) if messagebox.askyesno('停止服務','確定停止翻譯服務與本專案的遠端通道？',parent=root) else None);stop_button.pack(side='left',padx=6)
    line(home,'已連結既有背景翻譯服務，關閉 App 不會中斷翻譯。\n可在 PSV 安裝頁匯出安裝檔。' if MANAGED else '第一次：1. API → 2. 連線 → 3. 安裝 PSV。\n之後：按「啟動翻譯服務」，在遊戲內按「譯」。\n電腦保持開機、不休眠。只保留最新截圖。')
    ttk.Separator(home,orient='horizontal').pack(fill='x',pady=(3,6))
    home_links=ttk.Frame(home);home_links.pack(fill='x')
    btn(home_links,'開啟安裝檔資料夾',lambda:open_shortcut(core.DATA/'export')).pack(side='left')
    btn(home_links,'使用說明',lambda:go(help_tab)).pack(side='left',padx=8)
    ttk.Label(prompt_tab,text='翻譯語言',style='Sub.TLabel').pack(anchor='w')
    language_var=tk.StringVar(value=core.prompt_store.language(core.PRIVATE))
    language_row=ttk.Frame(prompt_tab);language_row.pack(fill='x',pady=(3,0))
    def change_language():
        selected=language_var.get();old=core.prompt_store.language(core.PRIVATE)
        if selected==old:return
        if prompt_text.get('1.0','end-1c')!=core.prompt_store.load(core.PRIVATE):
            choice=messagebox.askyesnocancel('Prompt 尚未儲存','是否先儲存目前語言的 Prompt 再切換？',parent=root)
            if choice is None:language_var.set(old);return
            if choice:
                save_prompt()
                if prompt_text.get('1.0','end-1c')!=core.prompt_store.load(core.PRIVATE):language_var.set(old);return
        try:
            value=core.prompt_store.set_language(core.PRIVATE,selected)
            show_prompt(value);status.set('翻譯語言已切換，下次翻譯生效。')
        except (ValueError,OSError) as exc:
            language_var.set(old);messagebox.showerror('無法切換語言',error(exc),parent=root)
    for label,value in (('繁體中文','traditional'),('簡體中文','simplified')):
        ttk.Radiobutton(language_row,text=label,value=value,variable=language_var,command=change_language).pack(side='left',padx=(0,12))
    def preview_font():
        from PIL import Image,ImageTk
        popup=tk.Toplevel(root);popup.title('PSV 字型渲染預覽');popup.geometry('940x520');popup.minsize(640,460)
        body=ttk.Frame(popup,padding=18);body.pack(fill='both',expand=True)
        ttk.Label(body,text='PSV 字幕實際渲染預覽',style='Sub.TLabel').pack(anchor='w')
        line(body,'使用與遊戲字幕相同的 1-bit 點陣渲染；不呼叫 AI，也不需要連接 PSV。')
        controls=ttk.Frame(body);controls.pack(fill='x')
        sample_lang=tk.StringVar(value=language_var.get());size=tk.StringVar(value='26')
        editor=tk.Text(body,height=4,wrap='word',font=('TkDefaultFont',14));editor.pack(fill='x',pady=(6,8))
        ttk.Label(controls,text='範例').pack(side='left')
        sample_box=ttk.Combobox(controls,textvariable=sample_lang,values=('traditional','simplified'),state='readonly',width=13);sample_box.pack(side='left',padx=6)
        # Human-readable choice labels, not internal keys.
        sample_box.configure(values=('繁體中文','簡體中文'));sample_lang.set('繁體中文' if language_var.get()=='traditional' else '簡體中文')
        ttk.Label(controls,text='字級').pack(side='left',padx=(14,0))
        ttk.Combobox(controls,textvariable=size,values=('16','20','24','26','28','32','36'),state='readonly',width=5).pack(side='left',padx=6)
        font_info=tk.StringVar();page_info=tk.StringVar();warning=tk.StringVar()
        ttk.Label(body,textvariable=font_info,style='Muted.TLabel').pack(anchor='w')
        preview=tk.Label(body,bg='#101820',bd=0);preview.pack(fill='x',pady=8)
        ttk.Label(body,textvariable=warning,style='Muted.TLabel',wraplength=850).pack(anchor='w')
        footer=ttk.Frame(body);footer.pack(fill='x',pady=6)
        images=[];page=0
        def display():
            if not images:return
            im=images[page];width=min(864,max(300,body.winfo_width()-36));height=round(im.height*width/im.width)
            photo=ImageTk.PhotoImage(im.convert('RGB').resize((width,height),Image.Resampling.NEAREST));preview.configure(image=photo,text='');preview.image=photo
            page_info.set(f'第 {page+1} / {len(images)} 頁')
        def render():
            nonlocal images,page
            try:
                images,name,family,suspects=core.font_preview(editor.get('1.0','end-1c'),int(size.get()));page=0
                font_info.set(f'使用字型：{name} · {family}')
                warning.set('疑似缺字：'+suspects if suspects else '未偵測到疑似缺字（仍請檢查畫面是否出現方框）。')
                display()
            except (ValueError,OSError) as exc:
                images=[];preview.configure(image='',text='無法渲染',fg='white');warning.set('字型渲染失敗：'+str(exc));page_info.set('')
        def load_sample(event=None):
            editor.delete('1.0','end');editor.insert('1.0',core.FONT_SAMPLES['traditional' if sample_lang.get()=='繁體中文' else 'simplified']);render()
        def flip(delta):
            nonlocal page
            if images:page=(page+delta)%len(images);display()
        ttk.Button(controls,text='重新渲染',command=render,style='Primary.TButton').pack(side='right')
        ttk.Button(footer,text='上一頁',command=lambda:flip(-1)).pack(side='left')
        ttk.Label(footer,textvariable=page_info).pack(side='left',padx=10)
        ttk.Button(footer,text='下一頁',command=lambda:flip(1)).pack(side='left')
        sample_box.bind('<<ComboboxSelected>>',load_sample);popup.bind('<Configure>',lambda e:display() if e.widget==popup else None)
        popup.after(100,load_sample)
        return popup
    ttk.Label(prompt_tab,text='切換後使用對應的預設或自訂 Prompt，下一次翻譯生效。',style='Muted.TLabel').pack(anchor='w',pady=(2,0))
    if unified:line(prompt_tab,'僅適用 AI 即時翻譯；本機翻譯保留翻譯包原有譯文。')
    ttk.Separator(prompt_tab,orient='horizontal').pack(fill='x',pady=(8,8))
    ttk.Label(advanced_tab,text='字型',style='Sub.TLabel').pack(anchor='w')
    font_preview_button=btn(advanced_tab,'預覽字型渲染',preview_font);font_preview_button.pack(anchor='w',pady=6)
    # Runtime data only; development and packaging directories are not needed.
    folders=[('服務資料' if MANAGED else '資料目錄',core.DATA),
             ('設定檔',core.PRIVATE),('遊戲截圖',core.DATA/'captures'),
             ('服務日誌',core.DATA/'logs'),('PSV 安裝檔',core.DATA/'export')]
    def open_shortcut(path):
        if path==core.DATA/'export' and not path.is_dir():
            go(install);return
        if not path.is_dir():
            messagebox.showinfo('資料夾不存在',str(path),parent=root);return
        open_folder(path)
    ttk.Separator(advanced_tab,orient='horizontal').pack(fill='x',pady=(10,8))
    ttk.Label(advanced_tab,text='開啟資料夾',style='Sub.TLabel').pack(anchor='w',pady=(0,8))
    folder_grid=ttk.Frame(advanced_tab);folder_grid.pack(fill='x')
    folder_buttons=[]
    for col in range(2):folder_grid.columnconfigure(col,weight=1,uniform='folders')
    for i,(label,path) in enumerate(folders):
        b=btn(folder_grid,label,lambda p=path:open_shortcut(p))
        b.grid(row=i//2,column=i%2,sticky='ew',padx=4,pady=4);folder_buttons.append(b)
    def refresh_service_status():
        running=services.running()
        service_label.set(('M4 服務運作中' if MANAGED else '運作中 · '+('遠端通道已啟動' if services.funnel and services.funnel.poll() is None else '等待 PSV')) if running else ('M4 服務目前未回應' if MANAGED else '未啟動'))
        service_badge.configure(bg='#e1f3ea' if running else C['bg'],fg=C['green'] if running else C['muted'])
        if unified:
            api_ready=core.api_configured();net_ready=bool(saved_cfg.get('mode'))
            ai_status.set(('API 已設定' if api_ready else 'API 尚未設定')+'　｜　'+('連線已儲存' if net_ready else '連線尚未設定'))
            ai_setup_button.configure(text='取得 AI 安裝檔' if api_ready and net_ready else '設定連線' if api_ready else '開始設定 AI 翻譯')
        if not closing:root.after(1500,refresh_service_status)
    # Network: only show the fields and steps relevant to the selected mode.
    cfg=core.read('native-remote.json',{}) or {}
    if MANAGED:
        try:cfg=services.config()
        except (ValueError,OSError) as exc:status.set(error(exc))
    saved_cfg=cfg.copy()
    mode=tk.StringVar(value=cfg.get('mode','lan'))
    host=tk.StringVar(value=cfg.get('bind_host') if cfg.get('mode','lan')=='lan' and cfg.get('bind_host') else core.guess_lan())
    vita=tk.StringVar(value=cfg.get('vita_ip',''))
    remote=tk.StringVar(value=cfg.get('endpoint','') if cfg.get('mode')=='remote' else '')
    port=tk.StringVar(value=str(cfg.get('endpoint_port',10000) if cfg.get('mode')=='remote' else 10000))
    saved_hint=tk.StringVar();network_result=tk.StringVar(value='');connection_verified=tk.BooleanVar(value=False)
    def compact_text(parent,text='',variable=None):
        opts={'textvariable':variable} if variable is not None else {'text':text}
        return ttk.Label(parent,style='Muted.TLabel',justify='left',wraplength=580,**opts)
    def step(parent,title):
        section=ttk.Frame(parent);section.pack(fill='x',pady=(0,9))
        ttk.Label(section,text=title,style='Sub.TLabel').pack(anchor='w',pady=(0,3))
        return section
    def step_button(parent,text,fn,primary=False):
        return btn(parent,text,fn,style='NetworkPrimary.TButton' if primary else 'Network.TButton')
    style.configure('Network.TButton',font=('TkDefaultFont',12),padding=(9,5),background=C['paper'],foreground=C['ink'],bordercolor=C['line'],relief='flat')
    style.map('Network.TButton',background=[('active',C['soft']),('disabled',C['bg'])],foreground=[('disabled',C['muted'])])
    style.configure('NetworkPrimary.TButton',font=('TkDefaultFont',12),padding=(9,5),background=C['accent'],foreground='white',bordercolor=C['accent'],relief='flat')
    style.map('NetworkPrimary.TButton',background=[('active',C['hover']),('disabled',C['line'])],foreground=[('disabled',C['muted']),('!disabled','white')])
    style.configure('Network.TEntry',padding=5,fieldbackground=C['bg'],foreground=C['ink'],bordercolor=C['line'])
    choice=step(net,'1. 選擇連線方式')
    choices=ttk.Frame(choice);choices.pack(fill='x')
    for i,(value,title,desc) in enumerate((('lan','同一 Wi-Fi','在家使用，無須安裝 Tailscale'),('remote','遠端連線','不同網路，需要 Tailscale'))):
        choices.columnconfigure(i,weight=1,uniform='netmode')
        item=ttk.Frame(choices,padding=(6,2));item.grid(row=0,column=i,sticky='nsew',padx=(0,4) if i==0 else (4,0))
        ttk.Radiobutton(item,text=title,value=value,variable=mode).pack(anchor='w')
        compact_text(item,desc).pack(anchor='w',padx=5)
    ttk.Separator(net).pack(fill='x',pady=(0,8))
    content=ttk.Frame(net);content.pack(fill='x')
    lan_form=ttk.Frame(content);remote_form=ttk.Frame(content)
    # LAN needs two local addresses, never Tailscale or a public port.
    ttk.Label(lan_form,text='2. 填寫區域網路 IP',style='Sub.TLabel').pack(anchor='w',pady=(0,4))
    lan_fields=ttk.Frame(lan_form);lan_fields.pack(fill='x');lan_fields.columnconfigure(1,weight=1)
    for i,(label,var) in enumerate((('電腦 IPv4',host),('PSV IPv4',vita))):
        ttk.Label(lan_fields,text=label).grid(row=i,column=0,sticky='w',pady=3)
        ttk.Entry(lan_fields,textvariable=var,style='Network.TEntry',width=32).grid(row=i,column=1,sticky='ew',padx=8,pady=3)
    step_button(lan_fields,'自動偵測',lambda:host.set(core.guess_lan())).grid(row=0,column=2,sticky='ew')
    compact_text(lan_form,'兩台裝置連到同一 Wi-Fi；PSV 的 IP 可在 VitaShell 的 FTP 畫面找到。').pack(anchor='w',pady=(3,0))
    # Remote setup follows the order in which a new user actually needs it.
    ttk.Label(remote_form,text='2. 安裝並登入 Tailscale',style='Sub.TLabel').pack(anchor='w',pady=(0,4))
    remote_actions=ttk.Frame(remote_form);remote_actions.pack(fill='x')
    step_button(remote_actions,'下載 Tailscale',lambda:open_url('https://tailscale.com/download')).pack(side='left')
    step_button(remote_actions,'偵測登入',lambda:task('偵測 Tailscale',core.remote_host,lambda v:(remote.set(v),status.set('已偵測登入，請儲存連線設定。'))),True).pack(side='left',padx=8)
    compact_text(remote_form,'只需在電腦安裝並登入，PSV 不用安裝。登入後按「偵測登入」。').pack(anchor='w',pady=(3,3))
    remote_fields=ttk.Frame(remote_form);remote_fields.pack(fill='x');remote_fields.columnconfigure(1,weight=1)
    ttk.Label(remote_fields,text='登入網域').grid(row=0,column=0,sticky='w')
    ttk.Entry(remote_fields,textvariable=remote,state='readonly',style='Network.TEntry',width=32).grid(row=0,column=1,sticky='ew',padx=8)
    advanced=tk.BooleanVar(value=False)
    advanced_row=ttk.Frame(remote_form)
    ttk.Label(advanced_row,text='Funnel Port').pack(side='left')
    ttk.Combobox(advanced_row,textvariable=port,values=tuple(map(str,core.ALLOWED_PORTS)),state='readonly',width=7).pack(side='left',padx=8)
    compact_text(advanced_row,'預設 10000；只有衝突時才需更換。').pack(side='left')
    def toggle_advanced():
        if advanced.get():advanced_row.pack(fill='x',pady=(3,0))
        else:advanced_row.pack_forget()
    ttk.Checkbutton(remote_form,text='進階：自訂連線 Port',variable=advanced,command=toggle_advanced).pack(anchor='w',pady=(3,0))
    ttk.Separator(net).pack(fill='x',pady=(8,8))
    save_section=step(net,'3. 儲存連線設定')
    save_row=ttk.Frame(save_section);save_row.pack(fill='x')
    def form_config():
        m=mode.get();h=host.get().strip();v=vita.get().strip();p=int(port.get())
        if m=='remote' and not remote.get():raise ValueError('請先安裝 Tailscale、登入，再按「偵測登入」。')
        return core.network_config(m,remote.get() if m=='remote' else h,v,p)
    def same_settings(a,b):
        return bool(b.get('mode')) and all(a.get(k)==b.get(k) for k in ('mode','endpoint','endpoint_port','bind_host','vita_ip'))
    def update_hint(*_):
        try:matched=same_settings(form_config(),saved_cfg)
        except (ValueError,TypeError):matched=False
        saved_hint.set('已儲存，可進行下一步。' if matched else '尚未儲存目前的設定。')
        if not matched:network_result.set('');connection_verified.set(False)
    def save_network():
        nonlocal saved_cfg
        try:desired=form_config()
        except (ValueError,TypeError) as exc:messagebox.showinfo('請完成設定',str(exc),parent=root);return
        if same_settings(desired,saved_cfg):
            status.set('連線設定未變更，可進行下一步。');update_hint();return
        if saved_cfg.get('mode') and not messagebox.askyesno('儲存連線設定','變更後可能暫時中斷翻譯，且需重新產生 PSV 安裝檔。確定儲存？',parent=root):return
        m=desired['mode'];h=desired['endpoint'];v=desired['vita_ip'];p=desired['endpoint_port']
        def save():
            if m=='remote' and core.remote_host()!=h:raise ValueError('Tailscale 網域已變更，請重新偵測登入。')
            if MANAGED:return services.apply_network(m,h,v,p)
            services.stop()
            return core.configure(m,h,v,p)
        def done(c):
            nonlocal saved_cfg
            saved_cfg=c.copy();update_hint()
            status.set('設定已儲存，請進行下一步。')
        task('儲存連線設定',save,done)
    save_network_button=step_button(save_row,'儲存連線設定',save_network,True);save_network_button.pack(side='left')
    compact_text(save_row,variable=saved_hint).pack(side='left',padx=12)
    # Keep the user's saved service unchanged until they explicitly save.
    def require_saved():
        try:desired=form_config()
        except (ValueError,TypeError):desired={}
        if not same_settings(desired,saved_cfg):
            messagebox.showinfo('請先儲存','請先完成第 2 步，再按「儲存連線設定」。',parent=root);return None
        return saved_cfg.copy()
    test_section=step(net,'4. 啟動服務並測試')
    lan_connect=ttk.Frame(test_section);remote_connect=ttk.Frame(test_section)
    def connected(c=None):
        if c is not None:
            try:
                if not same_settings(form_config(),c):return
            except (ValueError,TypeError):return
        network_result.set('連線測試成功！下一步：前往「PSV 安裝」。');connection_verified.set(True)
        status.set('TLS 連線成功；尚未測試 PSV 真機。')
    def lan_test():
        c=require_saved()
        if not c:return
        def run():
            if not services.running():services.start()
            core.test_tls(cfg=c,remote=False)
        connection_verified.set(False);network_result.set('')
        task('啟動服務及測試區網',run,lambda _:connected(c))
    lan_test_button=step_button(lan_connect,'啟動並測試連線',lan_test,True);lan_test_button.pack(anchor='w')
    compact_text(lan_connect,'先加入 API Key。此測試確認電腦接收端，PSV 安裝後才能驗證遊戲連線。').pack(anchor='w',pady=(3,0))
    def enable():
        c=require_saved()
        if not c:return
        if not messagebox.askyesno('啟用遠端通道','啟用後會公開加密接收端，只有持有專屬憑證的裝置能使用。確定啟用？',parent=root):return
        connection_verified.set(False);network_result.set('')
        def launch(approved=None):
            def run():
                if not services.running():services.start()
                return services.enable_funnel(approved)
            def done(conflict):
                if conflict is None:
                    network_result.set('請測試連線；若要求批准，先開啟批准頁面。');return
                owner=conflict.get('owner')
                kind='Funnel' if conflict['public'] else 'Serve'
                detail=f"Port {conflict['port']} · {kind}\n轉發至：{conflict['mapping']['TCPForward']}"
                if owner:detail+=f"\n前景程序 PID：{owner['pid']}"
                if messagebox.askyesno('遠端通道已被佔用',detail+'\n\n是否停止此通道並重新啟用 VitaTranslate？其他通道不會受到影響。',parent=root):
                    launch(conflict)
                else:network_result.set('已取消，保留原本通道。')
            task('啟動服務及遠端通道',run,done)
        launch()
    def approve():
        if not require_saved():return
        task('尋找官方批准頁',core.funnel_approval_url,lambda url:(open_url(url),network_result.set('完成瀏覽器批准後，再按「啟用遠端通道」，然後測試。')))
    def remote_test():
        c=require_saved()
        if not c:return
        if not services.running():messagebox.showinfo('請先啟用','請先按「啟用遠端通道」。',parent=root);return
        connection_verified.set(False);network_result.set('')
        task('測試遠端 TLS 連線',lambda:core.test_tls(cfg=c,remote=True),lambda _:connected(c))
    remote_buttons=ttk.Frame(remote_connect);remote_buttons.pack(fill='x')
    enable_button=step_button(remote_buttons,'① 啟用遠端通道',enable,True);enable_button.pack(side='left')
    approval_button=step_button(remote_buttons,'② 開啟批准頁面（如需要）',approve);approval_button.pack(side='left',padx=6)
    remote_test_button=step_button(remote_buttons,'③ 測試連線',remote_test);remote_test_button.pack(side='left')
    remote_help=ttk.Frame(remote_connect);remote_help.pack(fill='x',pady=(3,0))
    compact_text(remote_help,'依序操作；第②步僅在要求批准時使用。').pack(side='left')
    def disable_remote():
        if not require_saved():return
        if not messagebox.askyesno('關閉遠端通道','確定關閉目前已儲存的遠端通道？',parent=root):return
        connection_verified.set(False);network_result.set('')
        task('關閉遠端通道',services.stop_funnel,lambda _:network_result.set('遠端通道已關閉。'))
    disable_button=step_button(remote_help,'關閉遠端通道',disable_remote);disable_button.pack(side='right')
    result_row=ttk.Frame(net);result_row.pack(fill='x')
    result_label=compact_text(result_row,variable=network_result);result_label.configure(wraplength=400);result_label.pack(side='left',fill='x',expand=True)
    next_button=step_button(result_row,'前往 PSV 安裝',lambda:go(install),True)
    def update_next(*_):
        if connection_verified.get():next_button.pack(side='right',padx=(6,0))
        else:next_button.pack_forget()
    connection_verified.trace_add('write',update_next)
    def update_mode(*_):
        for panel in (lan_form,remote_form,lan_connect,remote_connect):panel.pack_forget()
        if mode.get()=='lan':lan_form.pack(fill='x');lan_connect.pack(fill='x')
        else:remote_form.pack(fill='x');remote_connect.pack(fill='x')
        network_result.set('');connection_verified.set(False);update_hint()
    mode.trace_add('write',update_mode)
    for var in (host,vita,remote,port):var.trace_add('write',update_hint)
    update_mode()
    # API
    provider_status=tk.StringVar()
    ttk.Label(keys,textvariable=provider_status,style='Sub.TLabel').pack(anchor='w')
    selector=ttk.Frame(keys);selector.pack(fill='x',pady=(8,10))
    groq_panel=ttk.Frame(keys)
    custom_panel=ttk.Frame(keys)
    luna_panel=ttk.Frame(keys)
    panels={'groq':groq_panel,'custom':custom_panel,'luna':luna_panel}
    provider_labels={'groq':'Groq','custom':'自訂 API','luna':'LunaTranslator'}
    viewed_provider=tk.StringVar(value='groq')
    api_test_result=tk.StringVar(value='尚未測試')
    api_test_detail=tk.StringVar(value='使用目前已啟用的 API 與模型進行測試。')
    def refresh_provider_status():
        name=provider_labels.get(core.active_provider(),'自訂 API')
        provider_status.set('目前使用：'+name+('（尚未設定 API Key）' if not core.api_configured() else ''))
    def show_provider(name):
        viewed_provider.set(name)
        for panel in panels.values():panel.pack_forget()
        panels.get(name,custom_panel).pack(fill='both',expand=True)
        refresh_provider_status()
    def use_groq():
        try:
            core.select_groq()
            set_test_state('idle','尚未測試','使用目前已啟用的 API 與模型進行測試。')
            show_provider('groq')
            status.set('已切換至 Groq，原有金鑰及設定保留。')
        except (ValueError,OSError) as exc:messagebox.showerror('無法切換',error(exc),parent=root)
    groq_tab_button=btn(selector,'Groq 設定',lambda:show_provider('groq'))
    groq_tab_button.pack(side='left')
    custom_button=btn(selector,'自訂 API 設定',lambda:show_provider('custom'))
    custom_button.pack(side='left',padx=8)
    luna_button=btn(selector,'LunaTranslator 設定',lambda:show_provider('luna'))
    luna_button.pack(side='left',padx=8)
    if MANAGED:
        custom_button.configure(state='disabled')
        protected_buttons.append(custom_button)
        luna_button.configure(state='disabled')
        protected_buttons.append(luna_button)
    ttk.Label(custom_panel,text='請使用可信且支援圖片輸入的 OpenAI-compatible API。',style='Muted.TLabel').pack(anchor='w')
    custom_cfg=core.custom_profile()
    custom_fields={}
    custom_form=ttk.Frame(custom_panel);custom_form.pack(fill='x',pady=(2,0))
    custom_form.columnconfigure(1,weight=1)
    for row,(field,label) in enumerate((('base_url','Base URL'),('model','Model'),('api_key','API Key'))):
        ttk.Label(custom_form,text=label).grid(row=row,column=0,sticky='w',padx=(0,12),pady=1)
        v=tk.StringVar(value=custom_cfg.get(field,''))
        custom_fields[field]=v
        ttk.Entry(custom_form,textvariable=v,show='●' if field=='api_key' else '').grid(row=row,column=1,sticky='ew',pady=1)
    ttk.Label(custom_panel,text='額外 API 參數（JSON；留空使用服務預設）').pack(anchor='w',pady=(4,1))
    editor_frame=ttk.Frame(custom_panel)
    extra_text=tk.Text(editor_frame,height=4,width=1,wrap='word',font=('TkFixedFont',12),bg=C['bg'],fg=C['ink'],insertbackground=C['ink'],highlightthickness=1,highlightbackground=C['line'],relief='flat',padx=6,pady=4,undo=True)
    extra_scroll=ttk.Scrollbar(editor_frame,orient='vertical',command=extra_text.yview)
    extra_text.configure(yscrollcommand=extra_scroll.set)
    extra_scroll.pack(side='right',fill='y');extra_text.pack(side='left',fill='both',expand=True)
    extra_text.insert('1.0',core.json.dumps(custom_cfg.get('extra_parameters',{}),ensure_ascii=False,indent=2))
    psv_effort_choice=tk.BooleanVar(value=custom_cfg.get('psv_reasoning_effort') is True)
    psv_effort_toggle=ttk.Checkbutton(custom_panel,text='使用 PSV 推理等級（僅覆蓋 reasoning_effort）',variable=psv_effort_choice)
    psv_effort_toggle.pack(anchor='w',pady=(1,0))
    def custom_form_config():
        raw=extra_text.get('1.0','end-1c').strip()
        try:extra=core.json.loads(raw) if raw else {}
        except ValueError as exc:raise ValueError('額外參數不是有效的 JSON，請檢查格式。') from exc
        if not isinstance(extra,dict):raise ValueError('額外參數必須是 JSON 物件，例如 {}。')
        return core.custom_api_config(*(custom_fields[k].get() for k in ('base_url','model','api_key')),extra_parameters=extra,psv_reasoning_effort=psv_effort_choice.get())
    def save_custom():
        try:
            core.save('custom-api.json',custom_form_config())
            set_test_state('idle','尚未測試','使用目前已啟用的 API 與模型進行測試。')
            show_provider('custom')
            status.set('自訂 API 已儲存並啟用，下次翻譯生效。')
        except (ValueError,OSError) as exc:messagebox.showerror('無法儲存',error(exc),parent=root)
    custom_save_button=btn(custom_panel,'儲存並使用自訂 API',save_custom,style='Primary.TButton')
    custom_save_button.pack(side='bottom',anchor='w',pady=3)
    editor_frame.pack(fill='both',expand=True,pady=(4,0))
    luna_cfg=core.luna_profile()
    luna_form=ttk.Frame(luna_panel);luna_form.pack(fill='x',pady=(2,0))
    luna_form.columnconfigure(1,weight=1)
    luna_fields={}
    for row,(field,label,default) in enumerate((('base_url','服務位址','http://127.0.0.1:2333'),('translator','翻譯器 ID（選填）',''))):
        ttk.Label(luna_form,text=label).grid(row=row,column=0,sticky='w',padx=(0,12),pady=1)
        v=tk.StringVar(value=luna_cfg.get(field) or default)
        luna_fields[field]=v
        ttk.Entry(luna_form,textvariable=v).grid(row=row,column=1,sticky='ew',pady=1)
    ttk.Label(luna_panel,text='LunaTranslator 需開啟「設定 → 網路服務」（預設埠 2333）。模型、金鑰與 Prompt 都在 Luna 內設定，本程式只轉送文字。',
              style='Muted.TLabel',wraplength=560,justify='left').pack(anchor='w',pady=(4,1))
    def save_luna():
        try:
            core.save_luna_api(luna_fields['base_url'].get(),luna_fields['translator'].get())
            set_test_state('idle','尚未測試','使用目前已啟用的 API 與模型進行測試。')
            show_provider('luna')
            status.set('LunaTranslator 已儲存並啟用，下次翻譯生效。')
        except (ValueError,OSError) as exc:messagebox.showerror('無法儲存',error(exc),parent=root)
    luna_save_button=btn(luna_panel,'儲存並使用 LunaTranslator',save_luna,style='Primary.TButton')
    luna_save_button.pack(side='bottom',anchor='w',pady=3)
    test_card=tk.Frame(keys,bg=C['bg'],highlightbackground=C['line'],highlightthickness=1,padx=10,pady=4)
    test_card.pack(side='bottom',fill='x',pady=(8,0))
    test_row=tk.Frame(test_card,bg=C['bg']);test_row.pack(fill='x')
    tk.Label(test_row,text='圖片翻譯測試（目前使用）',font=('TkDefaultFont',13,'bold'),bg=C['bg'],fg=C['ink']).pack(side='left')
    api_test_label=tk.Label(test_row,textvariable=api_test_result,font=('TkDefaultFont',11,'bold'),fg=C['muted'],bg=C['bg'])
    api_test_label.pack(side='left',padx=12)
    def set_test_state(state,headline,detail):
        api_test_result.set(headline);api_test_detail.set(detail)
        api_test_label.configure(fg={'idle':C['muted'],'working':C['accent'],'success':C['green'],'error':'#B42318'}[state])
    def run_api_test():
        if not core.api_configured():
            set_test_state('error','尚未設定 API','請先儲存並啟用可用的 API。');return
        set_test_state('working','測試中…','正在送出日文圖片，等待模型回覆。')
        def show_result(result):
            headline,detail=core.api_test_feedback(result)
            set_test_state('success' if result.get('translation_status')=='translated' else 'error',headline,detail)
        def perform():
            try:return core.test_api_translation()
            except ValueError as exc:return {'translation_status':str(exc)}
            except Exception as exc:return {'translation_status':'api_error','error':type(exc).__name__}
        task('測試圖片翻譯',perform,show_result)
    api_test_button=btn(test_row,'測試翻譯',run_api_test,style='Primary.TButton')
    api_test_button.pack(side='right')
    test_body=tk.Frame(test_card,bg=C['bg']);test_body.pack(fill='x',pady=(5,0))
    test_body.columnconfigure(0,weight=1,uniform='test');test_body.columnconfigure(1,weight=1,uniform='test')
    for col,pane_heading,value in [(0,'日文測試圖',None),(1,'翻譯結果 / 排查提示',api_test_detail)]:
        pane=tk.Frame(test_body,bg=C['paper'],padx=8,pady=5);pane.grid(row=0,column=col,sticky='nsew',padx=(0,4) if col==0 else (4,0))
        tk.Label(pane,text=pane_heading,font=('TkDefaultFont',10),bg=C['paper'],fg=C['muted']).pack(anchor='w')
        label=tk.Label(pane,text=core.API_TEST_SENTENCE if value is None else '',textvariable=value,font=('TkDefaultFont',12),bg=C['paper'],fg=C['ink'],wraplength=285,justify='left',anchor='w')
        label.pack(fill='x',anchor='w')
        pane.bind('<Configure>',lambda event,l=label:l.configure(wraplength=max(100,event.width-16)))
    groq_head=ttk.Frame(groq_panel);groq_head.pack(fill='x')
    ttk.Label(groq_head,text='Groq API Key',style='Sub.TLabel').pack(side='left')
    groq_use_button=btn(groq_head,'啟用 Groq',use_groq,style='Primary.TButton')
    groq_use_button.pack(side='right')
    key_intro=ttk.Label(groq_panel,text='用量是上次呼叫 Groq 回傳的數字。\n可先取得 Groq Key（每個帳號有免費額度）。可用多個帳號申請多個 api Key，每個 Key 會自動輪流使用，避免達到分鐘限額',style='Muted.TLabel',wraplength=600,justify='left')
    key_intro.pack(anchor='w',pady=(5,9))
    keys.bind('<Configure>',lambda event:key_intro.configure(wraplength=max(200,event.width-44)))
    key_input=ttk.Frame(groq_panel);key_input.pack(fill='x',pady=6)
    entry=ttk.Entry(key_input,show='●');entry.pack(side='left',fill='x',expand=True,padx=(0,8))
    key_list_frame=ttk.Frame(groq_panel)
    key_canvas=tk.Canvas(key_list_frame,bg=C['paper'],bd=0,highlightthickness=0,width=1,height=1)
    key_scroll=ttk.Scrollbar(key_list_frame,orient='vertical',command=key_canvas.yview)
    key_canvas.configure(yscrollcommand=key_scroll.set)
    key_scroll.pack(side='right',fill='y');key_canvas.pack(side='left',fill='both',expand=True)
    key_cards=tk.Frame(key_canvas,bg=C['paper'])
    key_window=key_canvas.create_window((0,0),window=key_cards,anchor='nw')
    key_labels=[];key_buttons=[]
    def resize_key_cards(event=None):
        width=max(1,key_canvas.winfo_width())
        key_canvas.itemconfigure(key_window,width=width)
    def key_scrollregion(event=None):
        key_canvas.configure(scrollregion=key_canvas.bbox('all'))
    def key_wheel(event):
        if event.num in (4,5):direction=-1 if event.num==4 else 1
        else:direction=-1 if event.delta>0 else 1
        key_canvas.yview_scroll(direction*2,'units');return 'break'
    def bind_key_wheel(widget):
        for event in ('<MouseWheel>','<Button-4>','<Button-5>'):widget.bind(event,key_wheel)
        for child in widget.winfo_children():bind_key_wheel(child)
    key_canvas.bind('<Configure>',resize_key_cards)
    key_cards.bind('<Configure>',key_scrollregion)
    def copy_key(value):
        root.clipboard_clear();root.clipboard_append(value);status.set('已複製完整 Key，請勿公開分享。')
    def remove_key(value):
        last=len(core.key_rows())==1
        warning='確定移除最後一組 Groq Key？Groq 將無法翻譯，直到重新新增 Key；自訂 API 不受影響。' if last else '確定移除此組 Key？'
        if messagebox.askyesno('刪除 Key',warning,parent=root):
            task('移除 Key',lambda:core.delete_key_value(value),lambda _:refresh_keys())
    def refresh_keys():
        for b in key_buttons:
            if b in buttons:buttons.remove(b)
        key_buttons.clear();key_labels.clear()
        for child in key_cards.winfo_children():child.destroy()
        rows=core.key_rows(reveal=True)
        refresh_provider_status()
        key_count.set(f'已儲存 {len(rows)} 組金鑰')
        for i,value,requests,tokens,_,_ in rows:
            card=tk.Frame(key_cards,bg=C['bg'],highlightthickness=1,highlightbackground=C['line'],padx=12,pady=10)
            card.pack(fill='x',pady=(0,10),padx=(0,4))
            head=tk.Frame(card,bg=C['bg']);head.pack(fill='x')
            tk.Label(head,text=f'Key {i:02d}',font=('TkDefaultFont',12,'bold'),bg=C['bg'],fg=C['ink']).pack(side='left')
            for title,fn in [('刪除',lambda v=value:remove_key(v)),('複製',lambda v=value:copy_key(v))]:
                b=btn(head,title,fn);b.pack(side='right',padx=(6,0));key_buttons.append(b)
            key_field=tk.Frame(card,bg=C['bg']);key_field.pack(fill='x',pady=(8,10))
            key_field.columnconfigure(0,weight=1)
            field=ttk.Entry(key_field,width=1,font=('TkFixedFont',11))
            field.insert(0,value);field.configure(state='readonly')
            field.grid(row=0,column=0,sticky='ew');key_labels.append(field)
            hscroll=ttk.Scrollbar(key_field,orient='horizontal',command=field.xview)
            hscroll.grid(row=1,column=0,sticky='ew')
            def field_scroll(first,last,bar=hscroll):
                bar.set(first,last)
                if float(first)<=0 and float(last)>=1:bar.grid_remove()
                else:bar.grid()
            field.configure(xscrollcommand=field_scroll)
            def horizontal_wheel(event,widget=field):
                widget.xview_scroll(-3 if event.delta>0 else 3,'units');return 'break'
            field.bind('<Shift-MouseWheel>',horizontal_wheel)
            metrics=tk.Frame(card,bg=C['bg']);metrics.pack(fill='x')
            for col,(title,number) in enumerate([('每日請求剩餘 / 上限',requests),('每分鐘 Token 剩餘 / 上限',tokens)]):
                metrics.columnconfigure(col,weight=1,uniform='key_metrics')
                metric=tk.Frame(metrics,bg=C['paper'],padx=10,pady=8)
                metric.grid(row=0,column=col,sticky='nsew',padx=(0,5) if col==0 else (5,0))
                tk.Label(metric,text=title,font=('TkDefaultFont',10),bg=C['paper'],fg=C['muted'],anchor='w').pack(fill='x')
                tk.Label(metric,text=number,font=('TkDefaultFont',16,'bold'),bg=C['paper'],fg=C['ink'],anchor='w').pack(fill='x',pady=(4,0))
        if not rows:
            ttk.Label(key_cards,text='尚未新增 API Key',style='Muted.TLabel').pack(anchor='w',pady=20)
        bind_key_wheel(key_canvas)
        resize_key_cards();key_canvas.yview_moveto(0)
        key_canvas.after_idle(key_scrollregion)
    def add():
        value=entry.get().strip();entry.delete(0,'end')
        task('儲存 API Key',lambda:core.add_key(value),lambda _:refresh_keys())
    btn(key_input,'新增 Key',add,style='Primary.TButton').pack(side='right')
    kb=ttk.Frame(groq_panel);kb.pack(fill='x')
    key_count=tk.StringVar(value='')
    ttk.Label(kb,textvariable=key_count,style='Muted.TLabel').pack(side='left')
    btn(kb,'取得 Groq Key',lambda:open_url('https://console.groq.com/keys')).pack(side='right')
    btn(kb,'更新用量',refresh_keys).pack(side='right',padx=6)
    key_list_frame.pack(fill='both',expand=True,pady=(12,0))
    refresh_keys()
    show_provider(core.active_provider() if not MANAGED else 'groq')
    # Installation
    ttk.Label(install,text='3. 安裝到 PS Vita',style='Sub.TLabel').pack(anchor='w')
    line(install,'需要已破解的 PSV 和 VitaShell。' if unified else '需要已破解的 PSV 和 VitaShell。\n先完成 API 與連線設定，再產生專屬 VPK。')
    if unified:
        line(install,'依已儲存的連線設定自動選擇安裝版本。未設定連線時取得純離線版；已設定連線時取得完整版（本機離線翻譯＋AI 即時翻譯）。')
        line(install,'如果要使用 AI 翻譯，請先完善連線設定及 API 設定。')
    def export():
        dest=core.DATA/'export'
        if unified:
            # Only persisted settings determine the variant, never unsaved form fields.
            cfg=saved_cfg.copy()
            full=core.installer_variant(cfg)=='full'
            filename='VitaTranslate.vpk' if full else 'VitaTranslate-Offline.vpk'
            if full:
                message='即將取得完整版（本機離線翻譯＋AI 即時翻譯）。\n已儲存連線設定，將產生專屬 VPK。'
                if not core.api_configured():message+='\nAPI 尚未設定，使用 AI 翻譯前請先完成 API 設定。'
            else:
                message='即將取得純離線版（僅本機離線翻譯）。\n目前尚未完成連線設定。如果要使用 AI 翻譯，請先完善連線設定，再取得完整版。'
            message+='\n\n檔名：'+filename
            if (dest/filename).exists():message+='\n將覆寫同名安裝檔。'
            if not messagebox.askokcancel('確認安裝版本',message,parent=root):return
            task('取得完整版安裝檔' if full else '取得純離線安裝檔',lambda:core.export_files(dest,cfg=cfg,existing_only=True,require_api=False) if full else core.export_offline(dest),lambda p:open_folder(p))
            return
        if (dest/'VitaTranslate.vpk').is_file() and not messagebox.askyesno('覆寫匯出資料','更新專屬 VitaTranslate.vpk？',parent=root):return
        task('匯出 PSV 安裝檔',lambda:core.export_files(dest,cfg=services.config(),existing_only=True) if MANAGED else core.export_files(dest),lambda p:open_folder(p))
    export_button=btn(install,'取得安裝檔（VPK）' if unified else '產生 PSV 安裝檔（VPK）',export,style='Primary.TButton');export_button.pack(fill='x',pady=4 if unified else 8)
    line(install,'1. 關閉遊戲，開啟 VitaShell（USB 或 FTP）。\n2. 傳入並安裝上方取得的 VPK。\n3. 開啟管理器，確認部署插件、核心及規則庫。\n4. 首次安裝或更新核心後重新啟動 PSV 一次。\n5. 啟用遊戲 → 套用設定 → 開啟遊戲。' if unified else '1. 關閉遊戲，開啟 VitaShell（USB 或 FTP）。\n2. 傳入並安裝 VitaTranslate.vpk。\n3. 開啟管理器，自動部署插件與連線設定。\n4. 啟用遊戲 → 套用設定 → 重開遊戲。')
    line(install,'專屬 VPK 含私人連線憑證，不要分享。\n預發佈版不直接覆蓋相異的同版配對資料。' if unified else '更換 IP？重新產生 VPK、安裝並開啟管理器，再重開遊戲。\n專屬 VPK 含私人連線憑證，不要分享。')
    line(install,'Beta：先測一款遊戲。若沒有「譯」，先停用插件；不要修改核心設定。')
    btn(install,'開啟 GitHub 專案',lambda:open_url('https://github.com/losyoply/translate-vita')).pack(anchor='w',pady=8)
    # Local index export; independent of API, networking and service state.
    if index_supported:
        line(index_tab,'在電腦上建立索引，再將索引資料夾傳到 PSV。不需啟動翻譯服務或設定 API，原始翻譯包不會被修改。')
        ttk.Label(index_tab,text='1. 選擇原始翻譯包',style='Sub.TLabel').pack(anchor='w',pady=(4,4))
        index_source=tk.StringVar();index_title=tk.StringVar();index_dest=tk.StringVar(value=str(core.DATA/'offline-index'))
        def choose_index_file():
            p=filedialog.askopenfilename(parent=root,title='選擇翻譯包',filetypes=[('翻譯包','*.json *.sqlite *.sqlite3 *.db'),('所有檔案','*')])
            if p:index_source.set(p)
        source_row=ttk.Frame(index_tab);source_row.pack(fill='x',pady=(0,8))
        source_field=ttk.Entry(source_row,textvariable=index_source,state='readonly');source_field.pack(side='left',fill='x',expand=True,padx=(0,8))
        choose_file_button=btn(source_row,'選擇檔案',choose_index_file);choose_file_button.pack(side='right')
        ttk.Label(index_tab,text='2. 遊戲 Title ID',style='Sub.TLabel').pack(anchor='w',pady=(4,4))
        title_row=ttk.Frame(index_tab);title_row.pack(fill='x')
        title_field=ttk.Entry(title_row,textvariable=index_title,width=18);title_field.pack(side='left')
        ttk.Label(title_row,text='例如 PCSG01157（須與 PSV 遊戲相同）',style='Muted.TLabel').pack(side='left',padx=10)
        ttk.Label(index_tab,text='3. 選擇輸出資料夾',style='Sub.TLabel').pack(anchor='w',pady=(12,4))
        dest_row=ttk.Frame(index_tab);dest_row.pack(fill='x',pady=(0,8))
        ttk.Entry(dest_row,textvariable=index_dest,state='readonly').pack(side='left',fill='x',expand=True,padx=(0,8))
        def choose_index_dest():
            p=filedialog.askdirectory(parent=root,title='選擇索引輸出位置')
            if p:index_dest.set(p)
        btn(dest_row,'變更位置',choose_index_dest).pack(side='right')
        index_summary=tk.StringVar(value='尚未建立索引。')
        index_result=None
        def index_done(value):
            nonlocal index_result
            index_result=value
            index_summary.set(f'建立完成：{value.rows:,} 筆 · {value.size/1048576:.2f} MiB\n請將 {value.pack.name} 資料夾複製到：\n{value.vita_parent}')
            status.set('索引建立完成，原始翻譯包保留。')
        def start_index():
            if not index_source.get():messagebox.showinfo('選擇翻譯包','請先選擇翻譯包。',parent=root);return
            source,title,dest=index_source.get(),index_title.get(),index_dest.get()
            if not title.strip():messagebox.showinfo('遊戲 Title ID','請輸入 PSV 上相同的遊戲 Title ID。',parent=root);return
            index_summary.set('建立索引作業狀態請見視窗下方。')
            task('建立本機索引',lambda:offline_index.build_index(source,title,dest,index_helper),index_done)
        def reveal_index():
            p=Path(index_dest.get()).expanduser()
            if not p.is_dir():messagebox.showinfo('索引資料夾','請先建立索引。',parent=root);return
            open_folder(p)
        index_buttons=ttk.Frame(index_tab);index_buttons.pack(fill='x',pady=(6,8))
        index_build_button=btn(index_buttons,'建立索引',start_index,style='Primary.TButton');index_build_button.pack(side='left')
        index_reveal_button=btn(index_buttons,'開啟索引資料夾',reveal_index);index_reveal_button.pack(side='left',padx=8)
        ttk.Separator(index_tab,orient='horizontal').pack(fill='x',pady=(3,6))
        ttk.Label(index_tab,textvariable=index_summary,style='Muted.TLabel',wraplength=620,justify='left').pack(anchor='w',pady=(2,5))
        line(index_tab,'使用 VitaShell 複製整個 p 開頭的索引資料夾（不要覆蓋其他翻譯包）。在 PSV 管理器選用該包即可，不需重新建立索引。')
    # Prompt preferences: independent of API keys, hot-reloaded on each job.
    ttk.Label(prompt_tab,text='編輯prompt',style='Sub.TLabel').pack(anchor='w')
    line(prompt_tab,'編輯送給 AI 的完整 System Prompt。儲存後下一次翻譯生效，不用重啟服務。建議保留純文字輸出規則及［無文字］標記。')
    prompt_status=tk.StringVar(value='')
    # Reserve the toolbar before the editor receives the remaining space.
    prompt_frame=ttk.Frame(prompt_tab)
    prompt_scroll=ttk.Scrollbar(prompt_frame,orient='vertical');prompt_scroll.pack(side='right',fill='y')
    prompt_text=tk.Text(prompt_frame,width=1,height=1,wrap='word',undo=True,font=('TkDefaultFont',14),yscrollcommand=prompt_scroll.set,bg=C['bg'],fg=C['ink'],insertbackground=C['ink'],selectbackground=C['soft'],selectforeground=C['ink'],relief='flat',bd=0,padx=16,pady=14,spacing1=3,spacing3=5,highlightthickness=1,highlightbackground=C['line'],highlightcolor=C['accent'])
    prompt_text.pack(side='left',fill='both',expand=True);prompt_scroll.config(command=prompt_text.yview)
    def show_prompt(value):
        prompt_text.delete('1.0','end');prompt_text.insert('1.0',value);prompt_text.edit_modified(False)
        prompt_status.set(f'已載入 · {len(value)} / {core.prompt_store.MAX_PROMPT_CHARS} 字元')
    def save_prompt():
        try:
            value=core.prompt_store.save(core.PRIVATE,prompt_text.get('1.0','end-1c'))
            show_prompt(value);status.set('Prompt 已儲存，下次翻譯生效。')
        except (ValueError,OSError) as exc:messagebox.showerror('無法儲存',error(exc),parent=root)
    def reset_prompt():
        if messagebox.askyesno('恢復預設','確定將目前語言的 Prompt 恢復預設？',parent=root):
            try:show_prompt(core.prompt_store.reset(core.PRIVATE));status.set('已恢復預設 Prompt。')
            except OSError as exc:messagebox.showerror('無法儲存',error(exc),parent=root)
    def reload_prompt():
        if not prompt_text.edit_modified() or messagebox.askyesno('重新載入','放棄尚未儲存的修改？',parent=root):
            show_prompt(core.prompt_store.load(core.PRIVATE))
    prompt_bar=ttk.Frame(prompt_tab);prompt_bar.pack(fill='x',pady=6)
    save_button=btn(prompt_bar,'儲存 Prompt',save_prompt,style='Primary.TButton');save_button.pack(side='left')
    btn(prompt_bar,'恢復預設',reset_prompt).pack(side='left',padx=8)
    btn(prompt_bar,'重新載入',reload_prompt).pack(side='left')
    ttk.Label(prompt_tab,textvariable=prompt_status,style='Muted.TLabel').pack(anchor='w',pady=(0,4))
    prompt_frame.pack(fill='both',expand=True,pady=6)
    show_prompt(core.prompt_store.load(core.PRIVATE))
    def prompt_shortcut(event):
        save_prompt();return 'break'
    prompt_text.bind('<Control-s>',prompt_shortcut)
    if sys.platform=='darwin':prompt_text.bind('<Command-s>',prompt_shortcut)
    def prompt_dirty(event=None):
        value=prompt_text.get('1.0','end-1c')
        dirty=value!=core.prompt_store.load(core.PRIVATE)
        prompt_status.set(f'{"尚未儲存" if dirty else "已儲存"} · {len(value)} / {core.prompt_store.MAX_PROMPT_CHARS} 字元')
    prompt_text.bind('<KeyRelease>',prompt_dirty)
    # Help
    ttk.Label(help_tab,text='開始使用',style='Sub.TLabel').pack(anchor='w')
    if unified:
        ttk.Label(help_tab,text='本機離線翻譯',style='Sub.TLabel').pack(anchor='w',pady=(6,0))
        line(help_tab,'取得離線安裝檔 → VitaShell 安裝 → 開啟管理器確認部署 → 啟用遊戲並匯入、選用翻譯包。\n本機翻譯需要相容的 Hook 規則，不必設定 API 或開啟電腦服務。\n首次安裝或更新核心後需重新啟動 PSV 一次。')
        ttk.Label(help_tab,text='AI 即時翻譯',style='Sub.TLabel').pack(anchor='w',pady=(6,0))
    line(help_tab,'已連結現有背景服務；變更連線需確認。\nPSV 安裝：產生一個專屬 VPK 並在 VitaShell 安裝。\n遊戲內：點齒輪框選對話，按「譯」。' if MANAGED else 'API 管理：新增 Groq Key 或設定自訂圖片翻譯 API。\n連線設定：選擇區網或遠端並儲存。\nPSV 安裝：產生一個專屬 VPK 並在 VitaShell 安裝。\n首頁：啟動翻譯服務；遠端模式另啟用 Funnel。\n遊戲內：點齒輪框選對話，按「譯」。')
    line(help_tab,'畫面會傳送到目前選擇的 API 服務。請勿翻譯含私人資料的畫面。\n電腦不能休眠。429＝額度不足，稍後再試。')
    line(help_tab,'桌面版使用 AI 看圖，不必安裝 OCR。\nWindows 若出現方框字，請安裝繁體中文系統字型。')
    btn(help_tab,'開啟應用程式資料／日誌',lambda:open_folder(core.DATA)).pack(anchor='w')
    btn(help_tab,'專案與問題回報',lambda:open_url('https://github.com/losyoply/translate-vita/issues')).pack(anchor='w',pady=6)
    def close():
        nonlocal closing
        if busy:
            messagebox.showinfo('請稍候','目前有操作尚未完成。',parent=root);return
        if prompt_text.get('1.0','end-1c')!=core.prompt_store.load(core.PRIVATE):
            choice=messagebox.askyesnocancel('Prompt 尚未儲存','是否先儲存 Prompt 再關閉？',parent=root)
            if choice is None:return
            if choice:
                save_prompt()
                if prompt_text.get('1.0','end-1c')!=core.prompt_store.load(core.PRIVATE):return
        closing=True
        if not MANAGED:services.stop()
        root.destroy()
    root.protocol('WM_DELETE_WINDOW',close)
    root.after(100,tick);root.after(100,refresh_service_status)
    if '--ui-smoke-test' in sys.argv:
        def check_prompt_layout():
            root.deiconify();root.geometry('960x690');go(home);root.update_idletasks();root.update()
            def visible_inside(w,container):
                return w.winfo_ismapped() and w.winfo_width()>1 and w.winfo_height()>15 and w.winfo_rooty()+w.winfo_height()<=container.winfo_rooty()+container.winfo_height() and w.winfo_rootx()+w.winfo_width()<=container.winfo_rootx()+container.winfo_width()
            if unified:
                assert all(visible_inside(w,home) for w in (offline_button,ai_setup_button,start_button,stop_button,home_links)),[(str(w),w.winfo_rooty()+w.winfo_height(),home.winfo_rooty()+home.winfo_height()) for w in (offline_button,ai_setup_button,start_button,stop_button,home_links)]
                assert not core.api_configured() and not saved_cfg.get('mode')
                ai_setup_button.invoke();root.update_idletasks();root.update();assert heading.get()=='API 金鑰'
                go(install);root.update_idletasks();root.update();assert visible_inside(export_button,install)
                from unittest.mock import patch
                with patch.object(messagebox,'askokcancel',return_value=False) as confirmation:
                    export_button.invoke();assert '純離線版' in confirmation.call_args.args[1] and not busy
                original_cfg=saved_cfg.copy()
                try:
                    saved_cfg.update({'mode':'lan','endpoint':'192.168.1.2','endpoint_port':18767,'token':'a'*64})
                    with patch.object(messagebox,'askokcancel',return_value=False) as confirmation:
                        export_button.invoke();assert '完整版' in confirmation.call_args.args[1] and 'API 尚未設定' in confirmation.call_args.args[1] and not busy
                finally:saved_cfg.clear();saved_cfg.update(original_cfg)
                print('Single installer button: offline/full confirmation, cancel preserves state, fresh-user AI setup visible',flush=True)
            go(advanced_tab);root.update_idletasks();root.update()
            assert len(folder_buttons)==5 and all(b.winfo_ismapped() and b.winfo_height()>15 for b in folder_buttons)
            assert all(visible_inside(b,advanced_tab) for b in folder_buttons)
            assert len(nav_buttons)==(8 if index_supported else 7)
            assert font_preview_button.winfo_ismapped()
            if index_supported:
                go(home);root.update_idletasks();root.update();assert visible_inside(index_home_button,home)
                index_home_button.invoke();root.update_idletasks();root.update();assert heading.get()=='離線索引'
                assert all(visible_inside(w,index_tab) for w in (source_field,choose_file_button,title_field,index_build_button,index_reveal_button))
                assert not core.api_configured();print('Local index page and dashboard entry visible without API',flush=True)
                go(advanced_tab);root.update_idletasks();root.update()
            preview_window=preview_font();root.update_idletasks();root.update();preview_window.destroy()
            go(prompt_tab);root.update_idletasks();root.update()
            language_var.set('simplified');change_language();assert core.prompt_store.load(core.PRIVATE)==core.prompt_store.DEFAULT_SIMPLIFIED_PROMPT
            language_var.set('traditional');change_language();assert core.prompt_store.load(core.PRIVATE)==core.prompt_store.DEFAULT_PROMPT
            navigate(net,'連線設定','選擇區域網路或遠端連線');root.update_idletasks();root.update()
            def inside(w):
                return w.winfo_ismapped() and w.winfo_rooty()+w.winfo_height()<=net.winfo_rooty()+net.winfo_height() and w.winfo_rootx()+w.winfo_width()<=net.winfo_rootx()+net.winfo_width()
            mode.set('lan');root.update_idletasks();root.update()
            assert lan_form.winfo_ismapped() and not remote_form.winfo_ismapped() and not remote_connect.winfo_ismapped()
            assert all(inside(w) and not w.instate(['disabled']) for w in (save_network_button,lan_test_button))
            assert not enable_button.winfo_ismapped() and not approval_button.winfo_ismapped()
            mode.set('remote');root.update_idletasks();root.update()
            assert remote_form.winfo_ismapped() and not lan_form.winfo_ismapped() and not lan_connect.winfo_ismapped()
            assert not advanced_row.winfo_ismapped()
            assert all(inside(w) and not w.instate(['disabled']) for w in (save_network_button,enable_button,approval_button,remote_test_button,disable_button)),[(w.cget('text'),w.winfo_rooty()+w.winfo_height(),net.winfo_rooty()+net.winfo_height()) for w in (save_network_button,enable_button,approval_button,remote_test_button,disable_button)]
            advanced.set(True);toggle_advanced();root.update_idletasks();root.update()
            assert inside(advanced_row) and inside(remote_test_button) and inside(disable_button)
            assert not next_button.winfo_ismapped()
            connected();root.update_idletasks();root.update();assert inside(next_button)
            advanced.set(False);toggle_advanced();mode.set('lan');root.update_idletasks();root.update();assert not next_button.winfo_ismapped()
            print('LAN and remote steps independently visible at minimum window size',flush=True)
            navigate(install,'PSV 安裝','匯出專屬安裝檔並啟用遊戲');root.update_idletasks();root.update()
            assert export_button.winfo_ismapped() and export_button.winfo_height()>15
            print('All navigation pages, installation export and five runtime shortcuts visible',flush=True)
            navigate(prompt_tab,'編輯prompt','自訂傳送給ai的提示詞');root.update_idletasks();root.update()
            assert save_button.winfo_ismapped() and save_button.winfo_height()>15
            assert save_button.winfo_rooty()+save_button.winfo_height()<=root.winfo_rooty()+root.winfo_height()
            assert save_button.winfo_rootx()+save_button.winfo_width()<=root.winfo_rootx()+root.winfo_width()
            assert prompt_text.winfo_height()>100
            assert save_button.winfo_rooty()<prompt_text.winfo_rooty()
            print('Prompt toolbar visible at minimum window size',flush=True)
            for i in range(8):core.add_key('gsk_'+str(i)*110)
            refresh_keys();navigate(keys,'API 金鑰','管理 Groq 或自訂 API');root.update_idletasks();root.update()
            assert len(key_labels)==8 and key_canvas.winfo_height()>100
            assert key_canvas.bbox('all')[2]<=key_canvas.winfo_width()
            for field in key_labels:
                assert len(field.get())==114
                assert field.winfo_width()<=key_canvas.winfo_width()
                assert field.xview()[1]<1
                field.xview_moveto(1)
                assert field.xview()[0]>0
                field.xview_moveto(0)
            assert key_canvas.yview()[1]<1
            print('Eight long keys scroll independently; no page-level horizontal overflow at minimum window size',flush=True)
            show_provider('custom');root.update_idletasks();root.update()
            assert custom_panel.winfo_ismapped()
            for name,value in [('base_url','https://example.invalid/v1'),('model','vision-test'),('api_key','test-key')]:custom_fields[name].set(value)
            extra_text.delete('1.0','end');extra_text.insert('1.0','{"enable_thinking": false, "temperature": 0.3}');root.update_idletasks();root.update()
            assert extra_text.winfo_ismapped() and custom_save_button.winfo_ismapped() and psv_effort_toggle.winfo_ismapped()
            assert api_test_button.winfo_ismapped() and api_test_label.winfo_ismapped()
            assert test_card.winfo_rooty()>=custom_panel.winfo_rooty()+custom_panel.winfo_height()
            psv_effort_choice.set(True)
            assert custom_save_button.winfo_rooty()+custom_save_button.winfo_height()<=root.winfo_rooty()+root.winfo_height()
            save_custom()
            assert core.active_provider()=='custom'
            assert core.custom_profile()['extra_parameters']=={'enable_thinking':False,'temperature':0.3}
            assert core.custom_profile()['psv_reasoning_effort'] is True
            groq_tab_button.invoke();root.update_idletasks();root.update()
            assert groq_panel.winfo_ismapped() and groq_use_button.winfo_ismapped()
            assert test_card.winfo_rooty()>=groq_panel.winfo_rooty()+groq_panel.winfo_height()
            assert core.active_provider()=='custom'
            for i in range(8):core.delete_key_value('gsk_'+str(i)*110)
            refresh_keys()
            assert not core.key_rows() and core.active_provider()=='custom' and core.api_configured()
            core.add_key('gsk_'+'x'*40);refresh_keys()
            assert core.active_provider()=='custom'
            groq_use_button.invoke()
            assert core.active_provider()=='groq' and len(core.key_rows())==1
            print('Provider browsing does not activate Groq; deleting all keys and explicit switching work',flush=True)
            close()
        failures=[]
        def smoke_error(exc,value,tb):
            import traceback
            traceback.print_exception(exc,value,tb,file=sys.stderr);failures.append(value);root.destroy()
        root.report_callback_exception=smoke_error
        root.after(250,check_prompt_layout)
    root.mainloop()
    if '--ui-smoke-test' in sys.argv and failures:raise SystemExit(1)

def self_test():
    import ssl
    import zipfile
    import requests
    from unittest.mock import patch
    import subprocess
    with patch.object(core,'tailscale_cli',return_value='tailscale-test'),patch.object(core.subprocess,'run',return_value=subprocess.CompletedProcess([],0,'{"BackendState":"Running","Self":{"DNSName":"vita.example.ts.net."}}','')) as run:
        assert core.remote_host()=='vita.example.ts.net'
        if sys.platform=='darwin':assert run.call_args.kwargs['env']['TAILSCALE_BE_CLI']=='1'
    with patch.object(core,'tailscale_cli',return_value='tailscale-test'),patch.object(core.subprocess,'run',side_effect=subprocess.TimeoutExpired('tailscale-test',12)):
        try:core.remote_host()
        except ValueError as exc:assert '逾時' in str(exc)
        else:raise AssertionError('Expected readable Tailscale timeout')
    import psutil
    occupied={'TCP':{'10000':{'TCPForward':'127.0.0.1:12345'},'8443':{'TCPForward':'127.0.0.1:9999'}},'AllowFunnel':{'example.ts.net:10000':True}}
    remaining={'TCP':{'8443':{'TCPForward':'127.0.0.1:9999'}}}
    with patch.object(core,'ts_json',return_value=occupied),patch.object(core.subprocess,'run') as command:
        conflict=core.check_funnel_conflict(10000)
        assert conflict['public'] and not conflict['scope']
        command.assert_not_called()
    with patch.object(core,'ts_json',side_effect=[occupied,remaining]),patch.object(core,'tailscale_cli',return_value='tailscale-test'),patch.object(core.subprocess,'run',return_value=subprocess.CompletedProcess([],0)) as command:
        assert core.check_funnel_conflict(10000,conflict) is None
        assert command.call_args.args[0]==['tailscale-test','funnel','--bg','--yes','--tcp=10000','off']
    foreground={'Foreground':{'test-session':occupied}}
    owner={'pid':12345,'created':123.0}
    with patch.object(core,'ts_json',return_value=foreground),patch.object(core,'foreground_owner',return_value=owner),patch.object(psutil,'Process') as process:
        pending=core.check_funnel_conflict(10000)
        assert pending['owner']==owner
        assert core.check_funnel_conflict(10000,conflict)==pending
        process.assert_not_called()
    with patch.object(core,'ts_json',side_effect=[foreground,remaining]),patch.object(core,'foreground_owner',return_value=owner),patch.object(psutil,'Process') as process:
        process.return_value.create_time.return_value=123.0
        assert core.check_funnel_conflict(10000,pending) is None
        process.return_value.terminate.assert_called_once()
        process.return_value.kill.assert_not_called()
    core.initialize()
    assert core.installer_variant({})=='offline' and core.installer_variant({'mode':'lan'})=='offline'
    if offline_index.helper_path(core.RESOURCE).is_file():
        source=core.DATA/'sample.json';source.write_text('{"　ＡＢＣ！ ":"測試"}',encoding='utf-8');original=source.read_bytes()
        result=offline_index.build_index(source,'PCSG01157',core.DATA/'index-test',offline_index.helper_path(core.RESOURCE))
        assert source.read_bytes()==original and result.rows==1 and result.size>0 and (result.pack/'index.sqlite').is_file()
        assert result.vita_parent=='ux0:data/VitaTranslateOffline/index/PCSG01157/' and not list(result.folder.rglob('selection.*'))
    if (core.RESOURCE/'desktop-assets'/'psv_translate_capture_v11.suprx').is_file():
        before=sorted(p.name for p in core.PRIVATE.iterdir())
        assert not core.api_configured() and not core.read('native-remote.json')
        offline=core.export_offline(core.DATA/'offline-test')/'VitaTranslate-Offline.vpk'
        assert offline.read_bytes()==(core.RESOURCE/'desktop-assets'/'VitaTranslate.vpk').read_bytes()
        assert sorted(p.name for p in core.PRIVATE.iterdir())==before
        network_only=core.configure('remote','vita-test.example.ts.net',port=10000)
        assert core.installer_variant(network_only)=='full' and not core.api_configured()
        with zipfile.ZipFile(core.export_files(core.DATA/'network-only-test',cfg=network_only,existing_only=True,require_api=False)/'VitaTranslate.vpk') as z:
            assert z.testzip() is None and 'payload/vitatranslate-network.bin' in z.namelist()
    core.add_key('gsk_'+'x'*40)
    assert core.key_rows()[0][1]=='xxxx'
    assert core.key_rows(reveal=True)[0][1]=='gsk_'+'x'*40
    core.add_key('gsk_'+'y'*40)
    core.delete_key_value('gsk_'+'y'*40)
    assert len(core.key_rows())==1
    cfg=core.configure('remote','vita-test.example.ts.net',port=10000)
    out=core.export_files(core.DATA/'export')
    import zipfile
    assert sorted(p.name for p in out.iterdir())==['VitaTranslate.vpk']
    with zipfile.ZipFile(out/'VitaTranslate.vpk') as vpk:
        assert vpk.testzip() is None
        assert len(vpk.read('payload/vitatranslate-network.bin'))==391
        assert len(vpk.read('payload/vitatranslate-admin.bin'))==391
        member='rc/plugin.suprx' if 'rc/plugin.suprx' in vpk.namelist() else 'payload/psv_translate_capture_v08.suprx'
        assert vpk.read(member).count(vpk.read('payload/vitatranslate-network.bin'))==1
        assert b'VITATRANSLATE_PAIRING_SLOT_2026_V1' not in vpk.read(member)
        assert vpk.read('payload/vitatranslate-admin.bin') not in vpk.read(member)
        if member=='rc/plugin.suprx':assert {'rc/broker.skprx','hooks/profiles.vjhp'}<=set(vpk.namelist())
        assert 'eboot.bin' in vpk.namelist()
    svc=core.Services()
    try:
        svc.start()
        status_url=f'http://127.0.0.1:{core.API_PORT}/api/status'
        assert requests.get(status_url,timeout=5).json()['provider']=='groq'
        original=core.read('translation.json')
        core.save_custom_api('https://example.invalid/v1/','vision-test','custom-test')
        assert core.api_configured() and core.active_provider()=='custom'
        api_status=requests.get(status_url,timeout=5).json()
        assert api_status['provider']=='custom' and api_status['model']=='vision-test' and api_status['translation_configured']
        assert 'api_key' not in api_status
        assert core.read('translation.json')==original
        assert core.custom_profile()['extra_parameters']=={}
        assert core.custom_profile()['psv_reasoning_effort'] is False
        core.save_custom_api('https://example.invalid/v1','vision-test','custom-test',{'enable_thinking':False,'temperature':0.3},psv_reasoning_effort=True)
        assert core.custom_profile()['extra_parameters']=={'enable_thinking':False,'temperature':0.3}
        assert core.custom_profile()['psv_reasoning_effort'] is True
        # The test uses the same multimodal translation path without saving or switching provider.
        import server,base64,io
        from PIL import Image
        before=core.custom_profile()
        class TestResponse:
            def raise_for_status(self):pass
            def json(self):return {'choices':[{'finish_reason':'stop','message':{'content':'明天也在這裡見面吧。'}}]}
        with patch.object(server.requests,'post',return_value=TestResponse()) as post:
            result=core.test_api_translation()
            assert result['translation']=='明天也在這裡見面吧。'
            body=post.call_args.kwargs['json']
            assert body['model']=='vision-test' and body['temperature']==0.3 and body['reasoning_effort']=='low'
            data=body['messages'][1]['content'][1]['image_url']['url']
            with Image.open(io.BytesIO(base64.b64decode(data.split(',',1)[1]))) as im:
                assert im.size==(1280,224) and im.convert('L').getextrema()[0]<200
            assert post.call_count==1
        assert core.custom_profile()==before and core.read('translation.json')==original
        for invalid in ([],{'stream':True},{'messages':[]},{'model':'other'},{'temperature':float('nan')}):
            try:core.save_custom_api('https://example.invalid/v1','vision-test','custom-test',invalid)
            except ValueError:pass
            else:raise AssertionError('Invalid extra parameters accepted')
        assert core.admin.pool_status()[33]==0
        with patch.object(core.admin,'CONFIG',core.PRIVATE/'not-configured.json'):
            assert core.admin.pool_status()[33]==0
        with patch.object(core,'key_rows',return_value=[]):
            assert core.api_configured()
            core.export_files(core.DATA/'export')
        core.select_groq()
        assert requests.get(status_url,timeout=5).json()['provider']=='groq'
        assert core.read('translation.json')==original and core.custom_profile()['api_key']=='custom-test'
        core.delete_key(0)
        assert not core.key_rows() and not core.api_configured()
        assert not requests.get(status_url,timeout=5).json()['translation_configured']
        assert core.read('translation.json')['api_key']==''
        core.save_custom_api('https://example.invalid/v1','vision-test','custom-test')
        assert core.api_configured()
        try:core.select_groq()
        except ValueError:pass
        else:raise AssertionError('Groq activated without a key')
        assert core.active_provider()=='custom'
        core.add_key('gsk_'+'x'*40)
        assert core.active_provider()=='custom'
        core.select_groq()
        assert core.api_configured() and core.read('translation.json')==original
        for path in ('/','/docs','/redoc','/openapi.json','/api/prompt'):
            assert requests.get(f'http://127.0.0.1:{core.API_PORT}{path}',timeout=5).status_code==404
        assert core.prompt_store.load(core.PRIVATE)==core.prompt_store.DEFAULT_PROMPT
        core.prompt_store.save(core.PRIVATE,'自訂測試')
        assert core.prompt_store.load(core.PRIVATE)=='自訂測試'
        assert core.prompt_store.reset(core.PRIVATE)==core.prompt_store.DEFAULT_PROMPT
        assert core.prompt_store.set_language(core.PRIVATE,'simplified')==core.prompt_store.DEFAULT_SIMPLIFIED_PROMPT
        core.prompt_store.save(core.PRIVATE,'自定义测试')
        assert core.prompt_store.set_language(core.PRIVATE,'traditional')==core.prompt_store.DEFAULT_PROMPT
        assert core.prompt_store.set_language(core.PRIVATE,'simplified')=='自定义测试'
        assert core.prompt_store.reset(core.PRIVATE)==core.prompt_store.DEFAULT_SIMPLIFIED_PROMPT
        for lang in core.FONT_SAMPLES:
            images,*_=core.font_preview(core.FONT_SAMPLES[lang]);assert images and images[0].size==(864,144)
        core.prompt_store.set_language(core.PRIVATE,'traditional')
        ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
        ctx.check_hostname=False
        ctx.load_verify_locations(cafile=str(core.PRIVATE/'psv-tls-cert.pem'))
        with socket.create_connection(('127.0.0.1',core.PORT),timeout=5) as raw:
            with ctx.wrap_socket(raw,server_hostname='vita-test.example.ts.net') as s:
                s.sendall(b'VTK2'+core.read('manager-admin.json')['token'].encode()+b'G')
                answer=b''
                while len(answer)<66:
                    more=s.recv(66-len(answer))
                    if not more:break
                    answer+=more
                assert len(answer)==66 and answer[0:1]==b'K' and answer[33]==1
    finally:
        svc.stop()
        if _test_directory:_test_directory.cleanup()

if __name__=='__main__':
    if '--worker-api' in sys.argv or '--worker-gateway' in sys.argv:worker()
    elif '--self-test' in sys.argv:self_test()
    else:main()
