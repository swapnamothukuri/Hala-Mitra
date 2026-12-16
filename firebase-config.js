import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";

const firebaseConfig = {
  apiKey: "AIzaSyDSbdFNv7Gy7abET_Pm4btzmeB-plhfK24",
  authDomain: "halamitra-219d2.firebaseapp.com",
  databaseURL: "https://halamitra-219d2-default-rtdb.firebaseio.com",
  projectId: "halamitra-219d2",
  storageBucket: "halamitra-219d2.firebasestorage.app",
  messagingSenderId: "112929361241",
  appId: "1:112929361241:web:cfa17c3dac8e8c172b9048",
  measurementId: "G-4WP703MSYN"
};

const app = initializeApp(firebaseConfig);
export const auth = getAuth(app);
export const db = getFirestore(app);