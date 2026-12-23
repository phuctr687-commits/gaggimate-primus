import { useCallback, useEffect, useRef, useState } from 'preact/hooks';
import {
  MACHINE_PROFILES,
  parseProfileSelection,
  profileToForm,
} from '../../../utils/machineProfiles.js';
import Section from '../../../components/Card.jsx';
import { InputGroupField, SettingsFormField } from '../../../components/SettingsFormField.jsx';

export function PrimusMachinePanel({ formData, onChange, setField }) {
  const selectedProfileId = parseProfileSelection(formData.machineProfileSelection)?.id || '';
  const isPrimusHardware = formData.primusSteamLevel !== undefined;
  const isPrimusSelected =
    selectedProfileId === 'wpm-primus' || selectedProfileId === 'wpm-primus-kd360s';
  const isPrimus360s =
    selectedProfileId === 'wpm-primus-kd360s' ||
    (!isPrimusSelected && Number(formData.primusModel ?? 0) === 1);

  const autoSeededRef = useRef(false);
  useEffect(() => {
    if (autoSeededRef.current || !isPrimusHardware) return;
    if (!formData.machineProfileSelection) {
      const targetId = Number(formData.primusModel ?? 0) === 1 ? 'wpm-primus-kd360s' : 'wpm-primus';
      const profile = MACHINE_PROFILES.find(p => p.id === targetId);
      if (profile) {
        autoSeededRef.current = true;
        const fields = profileToForm(profile);
        Object.entries(fields).forEach(([key, value]) => setField(key, value));
      }
    } else {
      autoSeededRef.current = true;
    }
  }, [formData.machineProfileSelection, formData.primusModel, isPrimusHardware, setField]);

  const syncPrimusModelDefaults = useCallback(
    nextModel => {
      setField('primusModel', nextModel);
      if (!formData.primusPidOverride) {
        const is360s = nextModel === 1;
        setField('primusPressKp', 3.0);
        setField('primusPressKi', is360s ? 0.8 : 1.0);
        setField('primusPressKd', 0.0);
        setField('primusPressHighKi', is360s ? 3.0 : 6.0);
        setField('primusFlowKp', is360s ? 1.8 : 3.0);
        setField('primusFlowKi', is360s ? 2.0 : 3.0);
        setField('primusFlowKd', is360s ? 0.35 : 0.15);
        setField('primusFlowMaxDuty', 100);
        setField('primusPressSampleMs', 300);
        setField('primusFlowSampleMs', is360s ? 250 : 500);
        setField('primusTxIntervalMs', 100);
      }
    },
    [formData.primusPidOverride, setField],
  );

  const prevProfileIdRef = useRef(selectedProfileId);
  useEffect(() => {
    if (prevProfileIdRef.current !== selectedProfileId) {
      prevProfileIdRef.current = selectedProfileId;
      if (selectedProfileId === 'wpm-primus-kd360s') {
        syncPrimusModelDefaults(1);
      } else if (selectedProfileId === 'wpm-primus') {
        syncPrimusModelDefaults(0);
      }
    }
  }, [selectedProfileId, syncPrimusModelDefaults]);

  const [paddleState, setPaddleState] = useState(null);
  const [thermalPid, setThermalPid] = useState({
    bkp: 10,
    bki: 7,
    bkd: 5,
    bff: 0,
    gkp: 3.2,
    gki: 1.2,
    gkd: 0,
    gff: 0,
    ms: 1000,
  });
  const [thermalMsg, setThermalMsg] = useState('');
  const [flowFf, setFlowFf] = useState({ a0: 0, a1: 0, a2: 0, a3: 0, enabled: false });
  const [flowFfMsg, setFlowFfMsg] = useState('');

  useEffect(() => {
    if (!isPrimusSelected) return undefined;
    let alive = true;
    const pollPaddle = () => {
      fetch('/api/primus/paddle')
        .then(r => (r.ok ? r.json() : null))
        .then(d => {
          if (alive && d) setPaddleState(d);
        })
        .catch(() => {});
    };
    fetch('/api/primus/thermal-pid')
      .then(r => (r.ok ? r.json() : null))
      .then(d => {
        if (alive && d) setThermalPid(d);
      })
      .catch(() => {});
    fetch('/api/primus/flow-ff')
      .then(r => (r.ok ? r.json() : null))
      .then(d => {
        if (alive && d) setFlowFf(d);
      })
      .catch(() => {});
    pollPaddle();
    const timer = setInterval(pollPaddle, 400);
    return () => {
      alive = false;
      clearInterval(timer);
    };
  }, [isPrimusSelected]);

  const handleTogglePaddle = useCallback(async enabled => {
    try {
      const r = await fetch(`/api/primus/paddle?enabled=${enabled ? 1 : 0}`, { method: 'POST' });
      if (r.ok) {
        const d = await r.json();
        setPaddleState(prev => (prev ? { ...prev, enabled: d.enabled } : d));
      }
    } catch {
      // ignore transient network errors
    }
  }, []);

  const handleSaveThermalPid = useCallback(
    async (reset = false) => {
      setThermalMsg(reset ? 'Restoring factory defaults...' : 'Saving...');
      try {
        const qs = reset
          ? 'reset=1'
          : `bkp=${thermalPid.bkp}&bki=${thermalPid.bki}&bkd=${thermalPid.bkd}&bff=${thermalPid.bff}&gkp=${thermalPid.gkp}&gki=${thermalPid.gki}&gkd=${thermalPid.gkd}&gff=${thermalPid.gff}&ms=${thermalPid.ms}`;
        const r = await fetch(`/api/primus/thermal-pid?${qs}`, { method: 'POST' });
        if (r.ok) {
          const d = await r.json();
          setThermalPid(d);
          setThermalMsg(reset ? 'Factory defaults restored (live)' : 'Saved to LittleFS (live)');
        } else {
          setThermalMsg('Save failed');
        }
      } catch {
        setThermalMsg('Network error');
      }
    },
    [thermalPid],
  );

  const handleSaveFlowFf = useCallback(
    async overrideCfg => {
      const cfg = overrideCfg || flowFf;
      setFlowFfMsg('Saving...');
      try {
        const qs = `a0=${Number(cfg.a0) || 0}&a1=${Number(cfg.a1) || 0}&a2=${Number(cfg.a2) || 0}&a3=${Number(cfg.a3) || 0}`;
        const r = await fetch(`/api/primus/flow-ff?${qs}`, { method: 'POST' });
        if (r.ok) {
          const d = await r.json();
          setFlowFf(d);
          setFlowFfMsg(d.enabled ? 'Saved & feedforward enabled (live)' : 'Cleared (pure PID)');
        } else {
          setFlowFfMsg('Save failed');
        }
      } catch {
        setFlowFfMsg('Network error');
      }
    },
    [flowFf],
  );

  useEffect(() => {
    if (!isPrimusSelected) return undefined;
    const onGlobalSave = () => {
      handleSaveFlowFf();
      handleSaveThermalPid(false);
    };
    window.addEventListener('primus-settings-save', onGlobalSave);
    return () => window.removeEventListener('primus-settings-save', onGlobalSave);
  }, [isPrimusSelected, handleSaveFlowFf, handleSaveThermalPid]);

  if (!isPrimusSelected) return null;

  return (
    <div className='lg:col-span-2'>
      <Section title='WPM Primus Hardware Settings'>
        <input type='hidden' name='primusModel' value={formData.primusModel ?? 0} />
        <div className='mb-4 flex flex-wrap items-center justify-between gap-2 text-sm'>
          <p className='text-base-content/70'>
            Synced with Machine Profile above and on-device Primus Settings; saved to LittleFS.
          </p>
          <span className='badge badge-outline badge-primary'>
            {isPrimus360s
              ? 'Active Model: KD360S (Dual Vibratory Pump · Steam 190°C)'
              : 'Active Model: KD360X (Gear Pump · Steam 200°C)'}
          </span>
        </div>
        <div className='grid grid-cols-1 gap-4 md:grid-cols-2'>
          <SettingsFormField
            label='Steam Level'
            htmlFor='primusSteamLevel'
            helpText={
              isPrimus360s
                ? 'Steam thermoblock pulse rate (Lv 1 gentle to Lv 7 strong; idle 160/175°C, active 190°C)'
                : 'Steam thermoblock pulse rate (Lv 1 gentle to Lv 7 strong; idle 175°C, active 200°C)'
            }
            noMargin
          >
            <select
              id='primusSteamLevel'
              name='primusSteamLevel'
              className='select select-bordered w-full'
              value={formData.primusSteamLevel ?? 4}
              onChange={onChange('primusSteamLevel')}
            >
              <option value={1}>Level 1 (Gentle · 900ms)</option>
              <option value={2}>Level 2 (800ms)</option>
              <option value={3}>Level 3 (700ms)</option>
              <option value={4}>Level 4 (Standard · 600ms)</option>
              <option value={5}>Level 5 (500ms)</option>
              <option value={6}>Level 6 (400ms)</option>
              <option value={7}>Level 7 (Strong · 300ms)</option>
            </select>
          </SettingsFormField>

          <SettingsFormField
            label='Reaction Time (Stock Pump PID Gain)'
            htmlFor='pumpGainLevel'
            helpText={
              Number(formData.primusModel ?? 0) === 1
                ? 'KD360S steady-state pressure Ki (Low 1.0 / Med 2.0 / High 3.0)'
                : 'KD360X stock pump inner-loop gain scale (Low 0.4x / Med 0.7x / High 1.0x)'
            }
            noMargin
          >
            <select
              id='pumpGainLevel'
              name='pumpGainLevel'
              className='select select-bordered w-full'
              value={formData.pumpGainLevel ?? 2}
              onChange={onChange('pumpGainLevel')}
            >
              {Number(formData.primusModel ?? 0) === 1 ? (
                <>
                  <option value={0}>Low (Ki=1.0 · Gentle)</option>
                  <option value={1}>Medium (Ki=2.0 · Balanced)</option>
                  <option value={2}>High (Ki=3.0 · Fast)</option>
                </>
              ) : (
                <>
                  <option value={0}>Low (0.4x · Gentle)</option>
                  <option value={1}>Medium (0.7x · Balanced)</option>
                  <option value={2}>High (1.0x · Stock Default)</option>
                </>
              )}
            </select>
          </SettingsFormField>

          <SettingsFormField
            label='Manual Brew Time Limit'
            htmlFor='primusMaxBrewSec'
            helpText='Maximum single-shot runtime safety limit in manual mode'
            noMargin
          >
            <select
              id='primusMaxBrewSec'
              name='primusMaxBrewSec'
              className='select select-bordered w-full'
              value={formData.primusMaxBrewSec ?? 180}
              onChange={onChange('primusMaxBrewSec')}
            >
              <option value={60}>1 min</option>
              <option value={120}>2 min</option>
              <option value={180}>3 min (Default)</option>
              <option value={300}>5 min</option>
              <option value={600}>10 min</option>
              <option value={0}>Unlimited</option>
            </select>
          </SettingsFormField>

          <SettingsFormField
            label='Auto Sleep'
            htmlFor='primusSleepMin'
            helpText='Enter Standby automatically after inactivity'
            noMargin
          >
            <select
              id='primusSleepMin'
              name='primusSleepMin'
              className='select select-bordered w-full'
              value={formData.primusSleepMin ?? 30}
              onChange={onChange('primusSleepMin')}
            >
              <option value={0}>Off</option>
              <option value={15}>15 min</option>
              <option value={30}>30 min (Default)</option>
              <option value={60}>60 min</option>
            </select>
          </SettingsFormField>

          <SettingsFormField
            label='Cleaning Reminder'
            htmlFor='primusCleanShots'
            helpText='Remind to backflush after the selected shot count'
            noMargin
          >
            <select
              id='primusCleanShots'
              name='primusCleanShots'
              className='select select-bordered w-full'
              value={formData.primusCleanShots ?? 100}
              onChange={onChange('primusCleanShots')}
            >
              <option value={0}>Off</option>
              <option value={50}>50 shots</option>
              <option value={100}>100 shots (Default)</option>
              <option value={200}>200 shots</option>
            </select>
          </SettingsFormField>

          <div className='flex flex-col justify-center'>
            <label
              htmlFor='primusFlowLimit'
              className='label cursor-pointer justify-start gap-3 px-0'
            >
              <input
                id='primusFlowLimit'
                name='primusFlowLimit'
                type='checkbox'
                className='toggle toggle-primary'
                checked={formData.primusFlowLimit ?? true}
                onChange={onChange('primusFlowLimit')}
              />
              <span className='font-medium'>Flow Limit Protection</span>
            </label>
            <p className='text-base-content/60 text-xs'>
              Caps peak pump flow to reduce puck disturbance during flow transitions
            </p>
          </div>
        </div>

        <details className='border-base-content/10 mt-5 border-t pt-4'>
          <summary className='cursor-pointer font-medium'>
            Advanced Pump PID & Loop Timing (Override Stock Defaults)
          </summary>
          <div className='mt-4 space-y-4'>
            <div className='flex flex-wrap items-center justify-between gap-3'>
              <label
                htmlFor='primusPidOverride'
                className='label cursor-pointer justify-start gap-3 px-0'
              >
                <input
                  id='primusPidOverride'
                  name='primusPidOverride'
                  type='checkbox'
                  className='toggle toggle-warning'
                  checked={!!formData.primusPidOverride}
                  onChange={onChange('primusPidOverride')}
                />
                <span className='font-medium'>Enable Custom Pump PID / Limit / Sample Period Override</span>
              </label>
              <button
                type='button'
                className='btn btn-outline btn-xs'
                onClick={() => {
                  const is360s = Number(formData.primusModel ?? 0) === 1;
                  setField('primusPressKp', 3.0);
                  setField('primusPressKi', is360s ? 0.8 : 1.0);
                  setField('primusPressKd', 0.0);
                  setField('primusPressHighKi', is360s ? 3.0 : 6.0);
                  setField('primusFlowKp', is360s ? 2.0 : 3.0);
                  setField('primusFlowKi', is360s ? 4.0 : 3.0);
                  setField('primusFlowKd', is360s ? 0.05 : 0.15);
                  setField('primusFlowMaxDuty', is360s ? 60 : 100);
                  setField('primusPressSampleMs', 300);
                  setField('primusFlowSampleMs', 500);
                  setField('primusTxIntervalMs', 100);
                }}
              >
                Reset to Model Defaults
              </button>
            </div>
            <p className='text-base-content/60 text-xs'>
              When disabled, runs exact stock model PID defaults. Enable to fine-tune pressure/flow PID, flow power cap, or control loop timing.
            </p>

            <fieldset
              disabled={!formData.primusPidOverride}
              className='grid grid-cols-1 gap-4 md:grid-cols-2 lg:grid-cols-4'
            >
              <SettingsFormField
                label='Pressure Kp'
                htmlFor='primusPressKp'
                helpText='Stock default: 3.0'
                noMargin
              >
                <input
                  id='primusPressKp'
                  name='primusPressKp'
                  type='number'
                  step='0.1'
                  min='0.1'
                  max='20'
                  className='input input-bordered w-full'
                  value={formData.primusPressKp ?? 3.0}
                  onChange={onChange('primusPressKp')}
                />
              </SettingsFormField>
              <SettingsFormField
                label='Pressure Ramp Ki'
                htmlFor='primusPressKi'
                helpText='KD360X=1.0 / KD360S=0.8'
                noMargin
              >
                <input
                  id='primusPressKi'
                  name='primusPressKi'
                  type='number'
                  step='0.1'
                  min='0'
                  max='20'
                  className='input input-bordered w-full'
                  value={formData.primusPressKi ?? 1.0}
                  onChange={onChange('primusPressKi')}
                />
              </SettingsFormField>
              <SettingsFormField
                label='Pressure Steady Ki'
                htmlFor='primusPressHighKi'
                helpText='KD360X=6.0 / KD360S=1.0~3.0'
                noMargin
              >
                <input
                  id='primusPressHighKi'
                  name='primusPressHighKi'
                  type='number'
                  step='0.1'
                  min='0'
                  max='20'
                  className='input input-bordered w-full'
                  value={formData.primusPressHighKi ?? 6.0}
                  onChange={onChange('primusPressHighKi')}
                />
              </SettingsFormField>
              <SettingsFormField
                label='Pressure Kd'
                htmlFor='primusPressKd'
                helpText='Stock default: 0.0'
                noMargin
              >
                <input
                  id='primusPressKd'
                  name='primusPressKd'
                  type='number'
                  step='0.01'
                  min='0'
                  max='5'
                  className='input input-bordered w-full'
                  value={formData.primusPressKd ?? 0.0}
                  onChange={onChange('primusPressKd')}
                />
              </SettingsFormField>

              <SettingsFormField
                label='Flow Kp'
                htmlFor='primusFlowKp'
                helpText='KD360X=3.0 / KD360S=2.0'
                noMargin
              >
                <input
                  id='primusFlowKp'
                  name='primusFlowKp'
                  type='number'
                  step='0.1'
                  min='0.1'
                  max='20'
                  className='input input-bordered w-full'
                  value={formData.primusFlowKp ?? 3.0}
                  onChange={onChange('primusFlowKp')}
                />
              </SettingsFormField>
              <SettingsFormField
                label='Flow Ki'
                htmlFor='primusFlowKi'
                helpText='KD360X=3.0 / KD360S=4.0'
                noMargin
              >
                <input
                  id='primusFlowKi'
                  name='primusFlowKi'
                  type='number'
                  step='0.1'
                  min='0'
                  max='20'
                  className='input input-bordered w-full'
                  value={formData.primusFlowKi ?? 3.0}
                  onChange={onChange('primusFlowKi')}
                />
              </SettingsFormField>
              <SettingsFormField
                label='Flow Kd'
                htmlFor='primusFlowKd'
                helpText='Stock: KD360X=0.15 / KD360S=0.05'
                noMargin
              >
                <input
                  id='primusFlowKd'
                  name='primusFlowKd'
                  type='number'
                  step='0.01'
                  min='0'
                  max='5'
                  className='input input-bordered w-full'
                  value={formData.primusFlowKd ?? 0.35}
                  onChange={onChange('primusFlowKd')}
                />
              </SettingsFormField>
              <InputGroupField
                label='Flow Mode Power Cap'
                htmlFor='primusFlowMaxDuty'
                unit='%'
                helpText='Maximum pump duty allowed in flow mode (up to 100%)'
                noMargin
              >
                <input
                  id='primusFlowMaxDuty'
                  name='primusFlowMaxDuty'
                  type='number'
                  step='1'
                  min='20'
                  max='100'
                  className='grow'
                  value={formData.primusFlowMaxDuty ?? 100}
                  onChange={onChange('primusFlowMaxDuty')}
                />
              </InputGroupField>

              <InputGroupField
                label='Pressure PID Sample Period'
                htmlFor='primusPressSampleMs'
                unit='ms'
                helpText='Stock 300ms, min 50ms'
                noMargin
              >
                <input
                  id='primusPressSampleMs'
                  name='primusPressSampleMs'
                  type='number'
                  step='10'
                  min='50'
                  max='1000'
                  className='grow'
                  value={formData.primusPressSampleMs ?? 300}
                  onChange={onChange('primusPressSampleMs')}
                />
              </InputGroupField>
              <InputGroupField
                label='Flow PID Sample Period'
                htmlFor='primusFlowSampleMs'
                unit='ms'
                helpText='Stock 500ms, min 50ms'
                noMargin
              >
                <input
                  id='primusFlowSampleMs'
                  name='primusFlowSampleMs'
                  type='number'
                  step='10'
                  min='50'
                  max='1000'
                  className='grow'
                  value={formData.primusFlowSampleMs ?? 500}
                  onChange={onChange('primusFlowSampleMs')}
                />
              </InputGroupField>
              <InputGroupField
                label='Power-Board UART Interval'
                htmlFor='primusTxIntervalMs'
                unit='ms'
                helpText='Default 100ms (10Hz), min 40ms (25Hz)'
                noMargin
              >
                <input
                  id='primusTxIntervalMs'
                  name='primusTxIntervalMs'
                  type='number'
                  step='10'
                  min='40'
                  max='200'
                  className='grow'
                  value={formData.primusTxIntervalMs ?? 100}
                  onChange={onChange('primusTxIntervalMs')}
                />
              </InputGroupField>
            </fieldset>
          </div>
        </details>

        <div className='border-base-content/10 mt-5 border-t pt-4'>
          <div className='mb-3 flex flex-wrap items-center justify-between gap-2'>
            <div>
              <div className='text-sm font-medium'>
                Flow Feedforward Coefficients (u_ff = a0 + a1·Q + a2·P + a3·Q·P)
              </div>
              <p className='text-base-content/60 text-xs'>
                All 0 by default (disabled / pure PID). Click Save Settings at bottom to apply.
              </p>
            </div>
            <div className='flex items-center gap-2'>
              <span className='text-base-content/60 text-xs'>
                {flowFfMsg || (flowFf.enabled ? 'Enabled' : 'Pure PID')}
              </span>
              <button
                type='button'
                className='btn btn-xs btn-outline'
                onClick={() => handleSaveFlowFf({ a0: 0, a1: 0, a2: 0, a3: 0 })}
              >
                Clear / Disable
              </button>
            </div>
          </div>
          <div className='grid grid-cols-2 gap-3 lg:grid-cols-4'>
            <InputGroupField label='a0 Offset' htmlFor='primusFfA0' noMargin>
              <input
                id='primusFfA0'
                type='number'
                step='0.01'
                className='w-full min-w-0 grow'
                value={flowFf.a0}
                onChange={e => setFlowFf(prev => ({ ...prev, a0: e.currentTarget.value }))}
              />
            </InputGroupField>
            <InputGroupField label='a1 Flow Q' htmlFor='primusFfA1' noMargin>
              <input
                id='primusFfA1'
                type='number'
                step='0.01'
                className='w-full min-w-0 grow'
                value={flowFf.a1}
                onChange={e => setFlowFf(prev => ({ ...prev, a1: e.currentTarget.value }))}
              />
            </InputGroupField>
            <InputGroupField label='a2 Pressure P' htmlFor='primusFfA2' noMargin>
              <input
                id='primusFfA2'
                type='number'
                step='0.01'
                className='w-full min-w-0 grow'
                value={flowFf.a2}
                onChange={e => setFlowFf(prev => ({ ...prev, a2: e.currentTarget.value }))}
              />
            </InputGroupField>
            <InputGroupField label='a3 Cross Q·P' htmlFor='primusFfA3' noMargin>
              <input
                id='primusFfA3'
                type='number'
                step='0.001'
                className='w-full min-w-0 grow'
                value={flowFf.a3}
                onChange={e => setFlowFf(prev => ({ ...prev, a3: e.currentTarget.value }))}
              />
            </InputGroupField>
          </div>
        </div>

        <div className='border-base-content/10 mt-5 border-t pt-4'>
          <div className='mb-3 flex flex-wrap items-center justify-between gap-2'>
            <div>
              <div className='text-sm font-medium'>Physical Paddle Switch & Live Position</div>
              <p className='text-base-content/60 text-xs'>
                Disabled by default; enable to use paddle as one-touch profile start/stop (saved to LittleFS).
              </p>
            </div>
            <label className='flex cursor-pointer items-center gap-2'>
              <input
                type='checkbox'
                className='toggle toggle-primary'
                checked={paddleState ? !!paddleState.enabled : true}
                onChange={e => handleTogglePaddle(e.currentTarget.checked)}
              />
              <span className='text-sm font-medium'>
                {paddleState?.enabled === false ? 'Paddle Disabled' : 'Paddle Enabled'}
              </span>
            </label>
          </div>
          {paddleState && (
            <div className='bg-base-200/60 rounded-lg p-3'>
              <progress
                className='progress progress-success w-full'
                value={Math.round((paddleState.ratio || 0) * 100)}
                max='100'
              />
              <div className='text-base-content/70 mt-1 flex flex-wrap justify-between gap-2 text-xs'>
                <span>
                  Live ADC: <b>{paddleState.adc}</b> (Calibrated {paddleState.min}..{paddleState.max})
                </span>
                <span>
                  Paddle: <b>{Math.round((paddleState.ratio || 0) * 100)}%</b> · State:{' '}
                  <b>
                    {!paddleState.enabled
                      ? 'Disabled'
                      : paddleState.active
                        ? 'Brewing'
                        : paddleState.idle
                          ? 'Idle Ready'
                          : 'Reset Required'}
                  </b>
                </span>
              </div>
            </div>
          )}
        </div>

        <details className='border-base-content/10 mt-5 border-t pt-4'>
          <summary className='cursor-pointer select-none text-sm font-medium'>
            Temperature PID Live Tuning (Coffee Boiler & Grouphead)
          </summary>
          <div className='mt-4 space-y-4'>
            <div className='flex flex-wrap items-center justify-between gap-2'>
              <p className='text-base-content/60 text-xs'>
                Stock defaults: Boiler 10/7/5 (FF 0), Grouphead 3.2/1.2/0 (FF 0), 1000ms period.
              </p>
              <div className='flex gap-2'>
                <button
                  type='button'
                  className='btn btn-sm btn-outline'
                  onClick={() => handleSaveThermalPid(true)}
                >
                  Reset Defaults
                </button>
              </div>
            </div>
            {thermalMsg && <div className='text-info text-xs'>{thermalMsg}</div>}
            <div className='grid grid-cols-2 gap-3 md:grid-cols-4'>
              <SettingsFormField label='Boiler Kp' htmlFor='primusBoilerKp' noMargin>
                <input
                  id='primusBoilerKp'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.bkp}
                  onInput={e => setThermalPid(p => ({ ...p, bkp: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Boiler Ki' htmlFor='primusBoilerKi' noMargin>
                <input
                  id='primusBoilerKi'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.bki}
                  onInput={e => setThermalPid(p => ({ ...p, bki: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Boiler Kd' htmlFor='primusBoilerKd' noMargin>
                <input
                  id='primusBoilerKd'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.bkd}
                  onInput={e => setThermalPid(p => ({ ...p, bkd: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Boiler Flow FF' htmlFor='primusBoilerFf' noMargin>
                <input
                  id='primusBoilerFf'
                  type='number'
                  step='0.5'
                  className='input input-bordered w-full'
                  value={thermalPid.bff}
                  onInput={e => setThermalPid(p => ({ ...p, bff: e.currentTarget.value }))}
                />
              </SettingsFormField>

              <SettingsFormField label='Grouphead Kp' htmlFor='primusGroupKp' noMargin>
                <input
                  id='primusGroupKp'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.gkp}
                  onInput={e => setThermalPid(p => ({ ...p, gkp: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Grouphead Ki' htmlFor='primusGroupKi' noMargin>
                <input
                  id='primusGroupKi'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.gki}
                  onInput={e => setThermalPid(p => ({ ...p, gki: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Grouphead Kd' htmlFor='primusGroupKd' noMargin>
                <input
                  id='primusGroupKd'
                  type='number'
                  step='0.1'
                  className='input input-bordered w-full'
                  value={thermalPid.gkd}
                  onInput={e => setThermalPid(p => ({ ...p, gkd: e.currentTarget.value }))}
                />
              </SettingsFormField>
              <SettingsFormField label='Grouphead Flow FF' htmlFor='primusGroupFf' noMargin>
                <input
                  id='primusGroupFf'
                  type='number'
                  step='0.5'
                  className='input input-bordered w-full'
                  value={thermalPid.gff}
                  onInput={e => setThermalPid(p => ({ ...p, gff: e.currentTarget.value }))}
                />
              </SettingsFormField>

              <InputGroupField label='Thermal PID Period' htmlFor='primusThermalMs' unit='ms' noMargin>
                <input
                  id='primusThermalMs'
                  type='number'
                  step='50'
                  min='200'
                  max='2000'
                  className='grow'
                  value={thermalPid.ms}
                  onInput={e => setThermalPid(p => ({ ...p, ms: e.currentTarget.value }))}
                />
              </InputGroupField>
            </div>
          </div>
        </details>
      </Section>
    </div>
  );
}
