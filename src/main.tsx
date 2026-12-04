import { createMemo, createSignal, onSettled } from "solid-js";
import { render } from "@solidjs/web";
import { bootProgress, createDesktop, type LoadingProgress } from "./desktop";
import "./style.css";

const locales = {
  ko_KR: "Korean",
  ja_JP: "Japanese",
  zh_CN: "Chinese (Simplified)",
  zh_TW: "Chinese (Traditional)",
};
function localeFrom(value: string | null): keyof typeof locales {
  return value && Object.hasOwn(locales, value) ? value as keyof typeof locales : "ko_KR";
}

function App() {
  const locale = localeFrom(localStorage.getItem("execute.wineLocale"));
  let canvas!: HTMLCanvasElement;
  let desktop: ReturnType<typeof createDesktop>;
  const [loading, setLoading] = createSignal<LoadingProgress | null>(bootProgress(1));
  const steps = createMemo(() => loading()?.steps);
  const [importing, setImporting] = createSignal(false);
  const [restarting, setRestarting] = createSignal(false);
  const [sound, setSound] = createSignal(false);

  const headerDisabled = () => !!loading() || restarting();
  const [expanded, setExpanded] = createSignal(true);

  onSettled(() => {
    desktop = createDesktop(canvas, {
      loading: setLoading,
      importing: setImporting,
      restarting: setRestarting,
      sound: setSound,
    });
    void desktop.boot(locale);
  });

  return (
    <>
      <header>
        <h1 hidden={!expanded()}>Execute</h1>
        <div id="toolbar" hidden={!expanded()}>
          <div class="actions">
            <label>
              Add EXE or ZIP
              <input
                type="file"
                accept=".exe,.zip"
                multiple
                disabled={headerDisabled() || importing()}
                onChange={(e) => {
                  const files = Array.from(e.currentTarget.files ?? []);
                  e.currentTarget.value = "";
                  void desktop.attach(files);
                }}
              />
            </label>
            <button
              disabled={headerDisabled()}
              aria-pressed={sound() ? "true" : "false"}
              onClick={() => void desktop.toggleSound()}
            >
              {sound() ? "Mute sound" : "Enable sound"}
            </button>
            <span class="locale-picker">
              <select
                aria-label="Wine locale"
                title="Change Wine locale and restart"
                disabled={headerDisabled() || importing()}
                onChange={(e) => {
                  localStorage.setItem("execute.wineLocale", localeFrom(e.currentTarget.value));
                  desktop.restart();
                }}
              >
                {Object.entries(locales).map(([value, label]) => (
                  <option value={value} selected={value === locale}>{label}</option>
                ))}
              </select>
            </span>
            <button disabled={headerDisabled()} onClick={() => desktop.restart()}>
              Restart
            </button>
          </div>
        </div>
        <button
          class="toggle"
          aria-controls="toolbar"
          aria-expanded={expanded() ? "true" : "false"}
          aria-label={expanded() ? "Collapse toolbar" : "Expand toolbar"}
          title={expanded() ? "Collapse toolbar" : "Expand toolbar"}
          onClick={() => setExpanded(!expanded())}
        >
          <span aria-hidden="true" />
        </button>
      </header>
      <main>
        <canvas
          id="wine-desktop"
          ref={(el) => {
            canvas = el;
          }}
          width="640"
          height="480"
          tabindex={0}
          aria-label="Wine desktop"
        />
        <div
          id="loading"
          aria-label="Desktop progress"
          hidden={!loading()}
        >
          <small role="status" aria-atomic="true">
            Step {loading()?.step} of {loading()?.steps.length}
            <span class="sr-only"> {loading()?.steps[(loading()?.step ?? 1) - 1]}</span>
          </small>
          <ol>
            {steps()?.map((label, index) => {
              const current = () => loading()?.step === index + 1;
              const done = () => (loading()?.step ?? 0) > index + 1;
              return (
                <li aria-current={current() ? "step" : undefined} class={done() ? "done" : ""}>
                  <span class="step-mark"
                    role={current() ? "progressbar" : undefined}
                    aria-hidden={current() ? undefined : "true"}
                    aria-label={current() ? label : undefined}
                    aria-valuenow={current() ? loading()?.percent : undefined}
                  >
                    <svg viewBox="0 0 20 20" aria-hidden="true">
                      <circle class="step-track" cx="10" cy="10" r="8" />
                      {current() && <circle
                        class={loading()?.percent === undefined ? "step-arc spinning" : "step-arc"}
                        cx="10" cy="10" r="8" pathLength="100"
                        stroke-dasharray={`${loading()?.percent ?? 25} 100`}
                      />}
                    </svg>
                    {done() && "✓"}
                  </span>
                  <span>{label}</span>
                </li>
              );
            })}
          </ol>
        </div>
      </main>
    </>
  );
}

render(() => <App />, document.getElementById("app")!);
