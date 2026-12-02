import { App, AppBootMode, AppSuspendMode, AppView, AppViewProps, Efb, RequiredProps } from "@efb/efb-api";
import { FSComponent, VNode } from "@microsoft/msfs-sdk";

import "./VirtualCrewEfb.scss";

/** Folder of the app in the EFB, defined by build.js */
declare const BASE_URL: string;

/** Web panel served by the Virtual Crew application (same page as the toolbar panel) */
const DEFAULT_PORT = 47820;
const PROBE_MS = 3000;

/**
 * The page of the Virtual Crew application in an iframe. The application is probed on localhost; while it does not
 * answer, a message is shown. The page asks the host with postMessage to capture the keyboard while a field has focus.
 */
class VirtualCrewView extends AppView<RequiredProps<AppViewProps, "bus">> {
  private readonly frameRef = FSComponent.createRef<HTMLIFrameElement>();
  private readonly messageRef = FSComponent.createRef<HTMLDivElement>();
  private readonly focusId = `VCREW_EFB_${Date.now()}`;
  private probeTimer: number | undefined;
  private frameLoaded = false;
  private inputFocused = false;
  private inputNumeric = false;
  private focusPoll: number | undefined;
  private lastLvar = 0;

  private readonly onMessage = (event: MessageEvent): void => {
    const data = event.data as { source?: string; type?: string; focused?: boolean; numeric?: boolean } | null;
    if (data && typeof data === "object" && data.source === "virtualcrew" && data.type === "inputFocus") {
      console.log(`VirtualCrew: input focus via message ${data.focused} numeric ${data.numeric}`);
      this.setInputFocus(data.focused === true, data.numeric === true);
    }
  };

  /** Input focus from the app (L:VCREW_INPUT_FOCUS: 0 none, 1 text, 2 numeric); only changes are applied */
  private readonly pollInputFocus = (): void => {
    let value = 0;
    try {
      value = Math.round(SimVar.GetSimVarValue("L:VCREW_INPUT_FOCUS", "number") as number) || 0;
    } catch {
      return;
    }
    if (value === this.lastLvar) {
      return;
    }
    this.lastLvar = value;
    console.log(`VirtualCrew: input focus via lvar ${value}`);
    this.setInputFocus(value > 0, value === 2);
  };

  private startFocusPoll(): void {
    if (this.focusPoll === undefined) {
      this.lastLvar = 0;
      this.focusPoll = window.setInterval(this.pollInputFocus, 100);
    }
  }

  private stopFocusPoll(): void {
    if (this.focusPoll !== undefined) {
      window.clearInterval(this.focusPoll);
      this.focusPoll = undefined;
    }
  }

  public onOpen(): void {
    window.addEventListener("message", this.onMessage);
    this.startFocusPoll();
    this.probe();
  }

  public onResume(): void {
    this.startFocusPoll();
    if (this.probeTimer === undefined) {
      this.probe();
    }
  }

  public onPause(): void {
    this.stopFocusPoll();
    this.setInputFocus(false);
  }

  public onClose(): void {
    window.removeEventListener("message", this.onMessage);
    this.stopFocusPoll();
    this.setInputFocus(false);
    if (this.probeTimer !== undefined) {
      window.clearTimeout(this.probeTimer);
      this.probeTimer = undefined;
    }
  }

  private port(): number {
    try {
      const port = SimVar.GetSimVarValue("L:VCREW_WEB_PORT", "number") as number;
      return port > 0 ? Math.floor(port) : DEFAULT_PORT;
    } catch {
      return DEFAULT_PORT;
    }
  }

  private probe(): void {
    const base = `http://localhost:${this.port()}/`;
    const xhr = new XMLHttpRequest();
    xhr.timeout = 2000;
    xhr.onload = (): void => this.onProbe(xhr.status === 200, base);
    xhr.onerror = (): void => this.onProbe(false, base);
    xhr.ontimeout = (): void => this.onProbe(false, base);
    try {
      xhr.open("GET", `${base}api/status`, true);
      xhr.send();
    } catch {
      this.onProbe(false, base);
    }
  }

  private onProbe(ok: boolean, base: string): void {
    const frame = this.frameRef.getOrDefault();
    if (frame) {
      if (ok && !this.frameLoaded) {
        frame.src = `${base}?host=efb`;
        this.frameLoaded = true;
      } else if (!ok && this.frameLoaded) {
        frame.src = "";
        this.frameLoaded = false;
      }
      frame.classList.toggle("vc-hidden", !ok);
    }
    this.messageRef.getOrDefault()?.classList.toggle("vc-hidden", ok);
    this.probeTimer = window.setTimeout(() => this.probe(), ok ? PROBE_MS * 2 : PROBE_MS);
  }

  /** While a field of the page has focus, keystrokes must not reach the sim bindings */
  private setInputFocus(focused: boolean, numeric = false): void {
    numeric = focused && numeric;
    if (focused === this.inputFocused && numeric === this.inputNumeric) {
      return;
    }
    try {
      if (this.inputFocused) {
        // unfocus first so that a change of the numeric flag (field to field) is applied
        Coherent.trigger("UNFOCUS_INPUT_FIELD", this.focusId);
      }
      if (focused) {
        Coherent.trigger("FOCUS_INPUT_FIELD", this.focusId, "", "", "", numeric);
      }
    } catch {
      // not in the simulator
    }
    this.inputFocused = focused;
    this.inputNumeric = numeric;
  }

  public render(): VNode {
    return (
      <div class="virtual-crew-efb">
        <div ref={this.messageRef} class="vc-message">
          Virtual Crew is not running
        </div>
        <iframe ref={this.frameRef} class="vc-frame vc-hidden" src="" />
      </div>
    );
  }
}

class VirtualCrewEfb extends App {
  /** Rendered once and kept: the page keeps its state when switching apps */
  public BootMode = AppBootMode.HOT;
  public SuspendMode = AppSuspendMode.SLEEP;

  public get name(): string {
    return "Virtual Crew";
  }

  public get icon(): string {
    return `${BASE_URL}/Assets/app-icon.svg`;
  }

  public async install(): Promise<void> {
    Efb.loadCss(`${BASE_URL}/VirtualCrewEfb.css`);
    return Promise.resolve();
  }

  /** Available in every aircraft: the application tells which ones it supports */
  public get compatibleAircraftModels(): string[] | undefined {
    return undefined;
  }

  public render(): VNode {
    return <VirtualCrewView bus={this.bus} />;
  }
}

Efb.use(VirtualCrewEfb);
