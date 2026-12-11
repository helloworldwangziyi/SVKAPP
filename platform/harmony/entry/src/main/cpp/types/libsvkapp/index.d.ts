export const create: (host: object, density: number) => object;
export const destroy: (app: object) => void;
export const setViewport: (app: object, width: number, height: number, left: number, top: number, right: number, bottom: number) => void;
export const touch: (app: object, action: number, pointerId: number, x: number, y: number, timeSeconds: number) => boolean;
export const handleBack: (app: object) => boolean;
export const render: (app: object, renderer: object, overlayRenderer: object, timeSeconds: number) => boolean;
export const onPause: (app: object) => void;
export const onResume: (app: object) => void;
