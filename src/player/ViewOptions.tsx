import { useId, useLayoutEffect, useRef, useState, type ReactNode } from 'react';

export function ViewOptions({ plot, children }: { plot: string; children: ReactNode }) {
  const [open, setOpen] = useState(false);
  const trigger = useRef<HTMLButtonElement>(null);
  const panel = useRef<HTMLDivElement>(null);
  const id = useId();
  useLayoutEffect(() => {
    if (!open) return;
    const anchor = trigger.current!, menu = panel.current!;
    const position = () => {
      const box = anchor.getBoundingClientRect();
      const below = innerHeight - box.bottom, above = box.top;
      const upward = below < 360 && above > below;
      menu.style.right = Math.max(8, innerWidth - box.right) + 'px';
      menu.style.maxHeight = Math.max(80, (upward ? above : below) - 16) + 'px';
      menu.style.top = upward ? 'auto' : box.bottom + 4 + 'px';
      menu.style.bottom = upward ? innerHeight - box.top + 4 + 'px' : 'auto';
    };
    const dismiss = (event: Event) => {
      if (!anchor.contains(event.target as Node) && !menu.contains(event.target as Node)) setOpen(false);
    };
    const escape = (event: KeyboardEvent) => {
      if (event.key === 'Escape') { setOpen(false); anchor.focus(); }
    };
    position();
    document.addEventListener('pointerdown', dismiss);
    document.addEventListener('focusin', dismiss);
    window.addEventListener('keydown', escape);
    window.addEventListener('resize', position);
    return () => {
      document.removeEventListener('pointerdown', dismiss);
      document.removeEventListener('focusin', dismiss);
      window.removeEventListener('keydown', escape);
      window.removeEventListener('resize', position);
    };
  }, [open]);
  return <>
    <button ref={trigger} className="view-options-trigger" aria-label={plot + ' view options'} aria-expanded={open}
      aria-controls={id} onClick={() => setOpen(value => !value)}>
      <svg aria-hidden="true" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.8">
        <path d="M3 7h4m5 0h9M3 17h9m5 0h4"/><circle cx="9.5" cy="7" r="2.5"/><circle cx="14.5" cy="17" r="2.5"/>
      </svg>View
    </button>
    <div ref={panel} className="view-options" id={id} role="group" aria-label={plot + ' options'} hidden={!open}>
      <strong>{plot} view</strong>
      {children}
    </div>
  </>;
}
