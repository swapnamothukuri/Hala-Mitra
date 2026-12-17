import { initializeApp } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-app.js";
import { getAuth } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-auth.js";
import { getFirestore } from "https://www.gstatic.com/firebasejs/10.12.2/firebase-firestore.js";

const firebaseConfig = {
  apiKey: "AIzaSyDtsZntx30ISr2mQGJEWWgsAXTnLRqP3eQ",
  authDomain: "church-wifi-prank.firebaseapp.com",
  projectId: "church-wifi-prank",
  storageBucket: "church-wifi-prank.firebasestorage.app",
  messagingSenderId: "638083084268",
  appId: "1:638083084268:web:e884ddff9eee0663885ac9",
  measurementId: "G-VNQDKL3850"
};

const app = initializeApp(firebaseConfig);
export const auth = getAuth(app);
export const db = getFirestore(app);