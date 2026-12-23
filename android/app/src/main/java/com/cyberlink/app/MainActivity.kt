package com.cyberlink.app

import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.viewModels
import com.cyberlink.app.ui.CyberLinkApp
import com.cyberlink.app.ui.CyberLinkViewModel

class MainActivity : ComponentActivity() {
    private val vm: CyberLinkViewModel by viewModels()

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.setFlags(
            WindowManager.LayoutParams.FLAG_SECURE,
            WindowManager.LayoutParams.FLAG_SECURE,
        )
        enableEdgeToEdge()
        setContent {
            CyberLinkApp(vm = vm)
        }
    }
}
