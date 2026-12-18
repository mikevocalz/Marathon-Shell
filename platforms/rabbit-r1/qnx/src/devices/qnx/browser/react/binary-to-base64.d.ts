// React Native 0.88.1 ships this utility as Flow source without a generated
// declaration. The toolbar passes only the Uint8Array overload.
declare module 'react-native/Libraries/Utilities/binaryToBase64' {
  export default function binaryToBase64(data: Uint8Array): string;
}
