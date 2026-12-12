export const ARAM_MODES = ['activity', 'activity-bits', 'bytes', 'bits', 'xor', 'xor-bits', 'entropy', 'entropy-bits', 'density', 'voice-activity', 'voice-activity-bits'] as const;
export type AramMode = typeof ARAM_MODES[number];
export type MemorySampling = 'nearest' | 'smooth' | 'area';
export const ARAM_MEASUREMENTS = ['activity', 'data', 'density'] as const;
export type AramMeasurement = typeof ARAM_MEASUREMENTS[number];
export type DataUnit = 'byte' | 'bit';
export type DataSelection = { mode: AramMeasurement; activityUnit?: DataUnit; dataUnit: DataUnit; dataXor: boolean; entropyUnit?: DataUnit; activityColor?: 'access' | 'voice' };
export const renderingMode = ({ mode, activityUnit, dataUnit, dataXor, activityColor }: DataSelection): AramMode =>
  mode === 'activity' ? activityColor === 'voice' ? activityUnit === 'bit' ? 'voice-activity-bits' : 'voice-activity' : activityUnit === 'bit' ? 'activity-bits' : 'activity' : mode === 'density' ? 'density' :
    dataXor ? dataUnit === 'bit' ? 'xor-bits' : 'xor' : dataUnit === 'bit' ? 'bits' : 'bytes';
export const isBitMode = (mode: AramMode) => mode === 'voice-activity-bits' || mode === 'activity-bits' || mode === 'bits' || mode === 'xor-bits' || mode === 'entropy-bits';
export const isVoiceMode = (mode: AramMode) => mode === 'voice-activity' || mode === 'voice-activity-bits';
export const isActivityMode = (mode: AramMode) => mode === 'activity' || mode === 'activity-bits' || isVoiceMode(mode);
export const isXorMode = (mode: AramMode) => mode === 'xor' || mode === 'xor-bits';
export const isEntropyMode = (mode: AramMode) => mode === 'entropy' || mode === 'entropy-bits';
export type AramGeometry = 'map' | 'waterfall';
export type WaterfallSeconds = 2 | 5 | 10;
export const modeLabels: Record<AramMode, string> = {
  density: 'Change density', 'voice-activity': 'DSP voice activity', 'voice-activity-bits': 'DSP voice activity (bits)',
  activity: 'Activity', 'activity-bits': 'Bit activity', bytes: 'Byte values', bits: 'Bits', xor: 'XOR bytes', 'xor-bits': 'XOR bits', entropy: 'Byte entropy', 'entropy-bits': 'Bit entropy',
};
